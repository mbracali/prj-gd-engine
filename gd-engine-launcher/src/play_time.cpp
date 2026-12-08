// SPDX-License-Identifier: LicenseRef-GDE-PolyForm-NC-1.0.0-plus-terms
// Guitar Dream Engine, https://github.com/mbracali/prj-gd-engine. See LICENSE and LICENSE-ADDITIONAL-TERMS.md.
#include "play_time.h"

#include <SDL3/SDL.h>

#include <cmath>
#include <cstdio>
#include <cstdlib>

namespace play_time {

namespace {

const std::string kDot = " \xC2\xB7 ";  // " · ", as the card's details line

int64_t readInt(const std::map<std::string, std::string>& config, const std::string& key) {
    auto it = config.find(key);
    if (it == config.end() || it->second.empty()) return 0;
    char* end = nullptr;
    const long long v = std::strtoll(it->second.c_str(), &end, 10);
    if (!end || *end != '\0' || v < 0) return 0;  // a hand-edited or broken value
    return int64_t(v);
}

// Days since 1970-01-01 of a calendar date (proleptic Gregorian).
int64_t dayNumber(int y, int m, int d) {
    y -= m <= 2;
    const int64_t era = (y >= 0 ? y : y - 399) / 400;
    const int64_t yoe = y - era * 400;
    const int64_t doy = (153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + d - 1;
    const int64_t doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
    return era * 146097 + doe - 719468;
}

bool localDate(int64_t when, SDL_DateTime& dt) {
    return SDL_TimeToDateTime(SDL_Time(when) * SDL_NS_PER_SECOND, &dt, true);
}

}  // namespace

Stats read(const std::map<std::string, std::string>& config, const std::string& gameId) {
    return {readInt(config, "playtime." + gameId), readInt(config, "lastplayed." + gameId)};
}

Stats record(std::map<std::string, std::string>& config, const std::string& gameId, double seconds, int64_t now) {
    Stats s = read(config, gameId);
    if (std::isfinite(seconds) && seconds > 0) s.seconds += int64_t(std::llround(seconds));
    s.lastPlayed = now;
    config["playtime." + gameId] = std::to_string(s.seconds);
    config["lastplayed." + gameId] = std::to_string(s.lastPlayed);
    return s;
}

std::string formatDuration(int64_t seconds) {
    if (seconds < 60) return "under 1 min";
    const int64_t minutes = seconds / 60, h = minutes / 60, m = minutes % 60;
    if (h == 0) return std::to_string(m) + " min";
    return std::to_string(h) + " h" + (m ? " " + std::to_string(m) + " min" : std::string());
}

std::string formatLastPlayed(int64_t daysAgo, int year, int month, int day) {
    if (daysAgo <= 0) return "today";  // also a clock set back
    if (daysAgo == 1) return "yesterday";
    if (daysAgo < 7) return std::to_string(daysAgo) + " days ago";
    static const char* kMonths[] = {"Jan", "Feb", "Mar", "Apr", "May", "Jun", "Jul", "Aug", "Sep", "Oct", "Nov", "Dec"};
    const char* mon = month >= 1 && month <= 12 ? kMonths[month - 1] : "?";
    return std::string(mon) + " " + std::to_string(day) + ", " + std::to_string(year);
}

std::string cardText(const Stats& s, int64_t now) {
    if (s.lastPlayed <= 0) return "";
    std::string text = "played " + formatDuration(s.seconds);
    SDL_DateTime then{}, today{};
    if (localDate(s.lastPlayed, then) && localDate(now, today)) {
        const int64_t days = dayNumber(today.year, today.month, today.day) - dayNumber(then.year, then.month, then.day);
        text += kDot + "last played " + formatLastPlayed(days, then.year, then.month, then.day);
    }
    return text;
}

int selfTest() {
    int fails = 0;
    auto check = [&](bool ok, const std::string& what) {
        std::printf("  [%s] %s\n", ok ? "ok" : "FAIL", what.c_str());
        if (!ok) ++fails;
    };
    auto eq = [&](const std::string& got, const std::string& want, const std::string& what) {
        check(got == want, what + ": \"" + got + "\"" + (got == want ? "" : " (want \"" + want + "\")"));
    };

    // The config keys and the accumulation.
    std::map<std::string, std::string> cfg = {{"iso.gd-game-02", "/discs/gh2.iso"}};
    Stats s = read(cfg, "gd-game-02");
    check(s.seconds == 0 && s.lastPlayed == 0, "a game never played reads 0 / 0");
    eq(cardText(s, 1765000000), "", "never played: no card text");
    s = record(cfg, "gd-game-02", 1234.6, 1765000000);
    check(s.seconds == 1235 && s.lastPlayed == 1765000000, "one run of 1234.6 s: 1235 s, last played set");
    eq(cfg["playtime.gd-game-02"], "1235", "config.txt playtime.gd-game-02");
    eq(cfg["lastplayed.gd-game-02"], "1765000000", "config.txt lastplayed.gd-game-02");
    s = record(cfg, "gd-game-02", 600.2, 1765003600);
    check(s.seconds == 1835 && s.lastPlayed == 1765003600, "a second run adds up (1835 s) and moves last played");
    check(read(cfg, "gd-game-02").seconds == 1835, "read gives back what record saved");
    check(read(cfg, "gd-game-01").seconds == 0, "other games untouched");
    eq(cfg["iso.gd-game-02"], "/discs/gh2.iso", "other config keys kept");
    s = record(cfg, "gd-game-02", -5, 1765007200);
    check(s.seconds == 1835, "a negative run time adds nothing");
    s = record(cfg, "gd-game-02", NAN, 1765007200);
    check(s.seconds == 1835, "a NaN run time adds nothing");
    cfg["playtime.gd-game-03"] = "12abc", cfg["lastplayed.gd-game-03"] = "-4";
    s = read(cfg, "gd-game-03");
    check(s.seconds == 0 && s.lastPlayed == 0, "broken values read as 0");

    // The duration.
    eq(formatDuration(0), "under 1 min", "0 s");
    eq(formatDuration(59), "under 1 min", "59 s");
    eq(formatDuration(60), "1 min", "60 s");
    eq(formatDuration(45 * 60 + 30), "45 min", "45 min 30 s");
    eq(formatDuration(3600), "1 h", "1 h");
    eq(formatDuration(3 * 3600 + 12 * 60 + 59), "3 h 12 min", "3 h 12 min 59 s");
    eq(formatDuration(250 * 3600 + 60), "250 h 1 min", "250 h 1 min");

    // Last played.
    eq(formatLastPlayed(0, 2026, 12, 8), "today", "same day");
    eq(formatLastPlayed(-1, 2026, 12, 9), "today", "clock set back");
    eq(formatLastPlayed(1, 2026, 12, 7), "yesterday", "1 day");
    eq(formatLastPlayed(6, 2026, 12, 2), "6 days ago", "6 days");
    eq(formatLastPlayed(7, 2026, 12, 1), "Dec 1, 2026", "7 days: the date");
    eq(formatLastPlayed(400, 2025, 11, 3), "Nov 3, 2025", "a year back");
    check(dayNumber(1970, 1, 1) == 0 && dayNumber(2026, 12, 8) - dayNumber(2026, 1, 1) == 341 &&
              dayNumber(2025, 1, 1) - dayNumber(2024, 1, 1) == 366,
          "calendar day numbers (2024 a leap year)");

    // The card text, in local time.
    const int64_t now = 1765000000;
    eq(cardText({2 * 3600 + 5 * 60, now}, now), "played 2 h 5 min" + kDot + "last played today", "card: played now");
    const std::string start = "played under 1 min" + kDot + "last played ";
    eq(cardText({30, now - 30 * 86400}, now).substr(0, start.size()), start, "card: played a month ago starts");
    check(cardText({30, now - 30 * 86400}, now).find(", 20") != std::string::npos, "card: a month ago shows the date");

    std::printf("play time selftest: %s (%d failed)\n", fails ? "FAIL" : "PASS", fails);
    return fails ? 1 : 0;
}

}  // namespace play_time
