// SPDX-License-Identifier: LicenseRef-GDE-PolyForm-NC-1.0.0-plus-terms
// Guitar Dream Engine, https://github.com/mbracali/prj-gd-engine. See LICENSE and LICENSE-ADDITIONAL-TERMS.md.
// A game's graphics API and internal resolution, chosen in the launcher
// (W12F-19b, #186). They are the game's own Enhanced Settings
// "graphics_backend" and "internal_res": the launcher reads and writes them in
// the game's enhanced.json (its save folder, as the game finds it), so the
// launcher and the game's own menu always show the same choice, and a game
// that would crash on its default backend can be set to another one before it
// starts. "Game default" removes the key: the game then takes its own default.
//
// Each game keeps enhanced.json in its own shape: gd01 flat (settings_version),
// gd02 / gd03 / gd05 flat with "format": "gdNN-enhanced", gd04 / gd06 / gd07 /
// gd10 {"version", "settings": {...}}. The file is changed in place: every
// other key and value stays as the game wrote it.
#pragma once

#include <string>
#include <vector>

namespace game_settings {

struct Choice {
    std::string value;  // the game's value ("" : the game's own default)
    std::string label;  // what the launcher shows
};

// Whether the launcher can set this game's graphics (a game with these settings).
bool supported(const std::string& gameId);

// The values the game offers on this platform, "Game default" first.
std::vector<Choice> apiChoices(const std::string& gameId);
std::vector<Choice> resolutionChoices(const std::string& gameId);
// The label of `value` in `choices` (the value itself when it is not one).
std::string label(const std::vector<Choice>& choices, const std::string& value);

// The game's enhanced.json, where the game itself keeps it.
std::string settingsPath(const std::string& gameId);

// The saved value of `key` ("graphics_backend" / "internal_res") in the
// game's enhanced.json at `path`, "" when unset (or no file).
std::string read(const std::string& gameId, const std::string& path, const std::string& key);
// Sets `key` to `value` ("" removes it) in the file at `path`, creating it in
// the game's shape when there is none. false: `error` says why (the file is
// then unchanged).
bool write(const std::string& gameId, const std::string& path, const std::string& key, const std::string& value,
           std::string& error);

// The same on the file's text (pure, for the self-test).
std::string readText(const std::string& gameId, const std::string& json, const std::string& key);
bool writeText(const std::string& gameId, std::string& json, const std::string& key, const std::string& value,
               std::string& error);

// Self-test (main.cpp --graphics-selftest): every game's file shape, set,
// read back, removed, other keys kept. 0 ok, 1 failed.
int selfTest();

}  // namespace game_settings
