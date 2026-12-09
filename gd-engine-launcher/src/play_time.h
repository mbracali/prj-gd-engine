// SPDX-License-Identifier: LicenseRef-GDE-PolyForm-NC-1.0.0-plus-terms
// Guitar Dream Engine, https://github.com/mbracali/prj-gd-engine. See LICENSE and LICENSE-ADDITIONAL-TERMS.md.
// Play time and last played per game (W12F-21, #142), shown on the game's
// card. Kept in the launcher's config.txt as playtime.<game id>=<whole
// seconds> and lastplayed.<game id>=<Unix seconds>: every Play that started
// the game adds how long it ran (GameRun::seconds) and sets the time it ended.
#pragma once

#include <cstdint>
#include <map>
#include <string>

namespace play_time {

struct Stats {
    int64_t seconds = 0;     // total play time
    int64_t lastPlayed = 0;  // Unix seconds the last run ended; 0 never played
};

// The saved stats of a game in the config map (absent or bad values read as 0).
Stats read(const std::map<std::string, std::string>& config, const std::string& gameId);
// Adds one run: `seconds` (rounded, never negative) to the total, `now` (Unix
// seconds) as the last played time. Gives the new stats.
Stats record(std::map<std::string, std::string>& config, const std::string& gameId, double seconds, int64_t now);

// "45 min", "3 h 12 min", "under 1 min".
std::string formatDuration(int64_t seconds);
// "today", "yesterday", "3 days ago", or the date ("Dec 7, 2026") from a week
// back on. `daysAgo` counts calendar days; y/m/d is the local date played.
std::string formatLastPlayed(int64_t daysAgo, int year, int month, int day);
// The card's text: "played 3 h 12 min · last played yesterday", "" when never
// played. `now` and the stats' time are Unix seconds, read in local time.
std::string cardText(const Stats& s, int64_t now);

// --playtime-selftest: the config keys, the accumulation and the card text.
int selfTest();

}  // namespace play_time
