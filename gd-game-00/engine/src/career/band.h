// SPDX-License-Identifier: LicenseRef-GDE-PolyForm-NC-1.0.0-plus-terms
// Guitar Dream Engine, https://github.com/mbracali/prj-gd-engine. See LICENSE and LICENSE-ADDITIONAL-TERMS.md.
#pragma once
// Career bands (owner 12-17): one TOML file per band in <saveDir>/bands/
// (the SDL pref dir, gd-engine/gd00/, next to controllers.json):
//
//   # The Jam! band
//   format = 1
//   name = "The Rockers"
//   created = 2026-12-17T14:03:11Z
//   money = 0
//
// For now only the name, the creation date and the money; the files will hold
// all the band's info later (a spec will come). Unknown keys are kept as they
// were read and written back, so newer files survive an older game.
//
// The band chosen in Career > Select a band is the career context: career().
//
// Dev: GD00_BANDS_DIR=<dir> reads and writes the bands there instead (tests,
// screenshots: the owner's bands stay untouched).
#include <cstdint>
#include <map>
#include <optional>
#include <string>
#include <vector>

namespace gd00 {

// ---- a minimal TOML: key = value lines (strings, integers, booleans, dates) -------

struct TomlValue {
    enum class Kind { String, Integer, Bool, Raw };  // Raw: a date-time or anything else, kept verbatim
    Kind kind = Kind::String;
    std::string str;  // String / Raw
    int64_t num = 0;  // Integer / Bool
};
// Keys of [tables] come as "table.key". False on a syntax error (line in *err).
bool parseToml(const std::string& text, std::map<std::string, TomlValue>& out, std::string* err = nullptr);
std::string tomlQuote(const std::string& s);  // a basic string, escaped
std::string tomlValue(const TomlValue& v);

// ---- bands --------------------------------------------------------------------------

struct CareerBand {
    std::string id;       // the file's name without ".toml" (a slug of the name)
    std::string name;
    std::string created;  // ISO 8601 UTC, "2026-12-17T14:03:11Z"
    int64_t money = 0;
    std::map<std::string, TomlValue> extra;  // keys this version does not know
};

std::string bandToToml(const CareerBand& b);
bool bandFromToml(const std::string& text, CareerBand& b, std::string* err = nullptr);

// "The Rockers!" -> "the-rockers"; never empty.
std::string bandSlug(const std::string& name);
// "2026-12-17T14:03:11Z" -> "DEC 17, 2026" (the text itself when it is not a date).
std::string bandDateLabel(const std::string& created);
// 12345 -> "$12,345".
std::string moneyLabel(int64_t money);
std::string nowIso8601();

// The bands folder: GD00_BANDS_DIR or <saveDir>bands/ (with a trailing slash).
std::string bandsDir(const std::string& saveDir);
// Every band file in `dir`, oldest first (unreadable files are logged and skipped).
std::vector<CareerBand> loadBands(const std::string& dir);
// Writes <dir>/<id>.toml (through a temporary file); creates `dir`.
bool saveBand(const std::string& dir, const CareerBand& b, std::string* err = nullptr);
// A new band: a unique id from the name, money 0, created now; saved.
bool createBand(const std::string& dir, const std::string& name, CareerBand& out, std::string* err = nullptr);

// ---- the career context ----------------------------------------------------------------

struct CareerContext {
    std::optional<CareerBand> band;  // the band chosen in Career > Select a band
};
CareerContext& career();

}  // namespace gd00
