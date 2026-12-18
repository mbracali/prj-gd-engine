// SPDX-License-Identifier: LicenseRef-GDE-PolyForm-NC-1.0.0-plus-terms
// Guitar Dream Engine, https://github.com/mbracali/prj-gd-engine. See LICENSE and LICENSE-ADDITIONAL-TERMS.md.
#pragma once
// The Enhanced settings of The Jam! (owner's Wave 01 table, section 0):
// one table of options drives the Enhanced menu, the defaults, the Modes
// presets and the saved file <save dir>/enhanced.json
// ({"version": 1, "settings": {key: value}}; written to .tmp then renamed).
// Every value is a string id; Check options use "on" / "off"; Slider options
// are a Choice drawn as a bar (the Volume Mix: "0".."100" percent).
#include <functional>
#include <map>
#include <string>
#include <vector>

namespace gd00 {

enum class OptKind { Section, Button, Check, Choice, Slider };

struct Choice {
    std::string id;
    std::string label;
    bool built = true;   // false: shown greyed with the warning sign (not built yet)
};

struct Option {
    std::string key;     // settings key ("bloom"), or the button's action id ("mode_potato")
    std::string label;   // the row's text
    OptKind kind = OptKind::Choice;
    std::vector<Choice> choices;  // Choice kind
    std::string help;    // the explanation pop-up
    bool built = true;   // false: the whole row is greyed (not built yet)
};

class Settings {
public:
    // Loads <dir>/enhanced.json over the defaults (unknown keys and invalid
    // values are dropped).
    void load(const std::string& saveDir);
    bool save() const;

    const std::vector<Option>& options() const { return options_; }
    const Option* option(const std::string& key) const;

    const std::string& get(const std::string& key) const;
    bool on(const std::string& key) const { return get(key) == "on"; }
    // The index of the current value in the option's choices (levels: 0 = none).
    int level(const std::string& key) const;
    // 0..1 strength of a level option (none = 0, the last choice = 1).
    float strength(const std::string& key) const;
    int intValue(const std::string& key, int fallback = 0) const;
    // Volume Mix keys ("vol_master", "vol_guitar"...): they apply at once,
    // outside the Enhanced menu's draft, and the Modes presets leave them alone.
    static bool isVolume(const std::string& key) { return key.rfind("vol_", 0) == 0; }

    // Sets a value (validated), saves, and calls the change listeners.
    bool set(const std::string& key, const std::string& value);
    // Steps a Choice / Check option by +-1 (wraps for checks, clamps for choices
    // over built entries).
    void step(const std::string& key, int dir);
    // Runs a Modes button: applies its preset. Returns false for unknown ids.
    bool applyMode(const std::string& modeId);
    const std::string& defaultOf(const std::string& key) const;

    using Listener = std::function<void(const std::string& key)>;
    void onChange(Listener l) { listeners_.push_back(std::move(l)); }
    void clearListeners() { listeners_.clear(); }

    // A draft (the Enhanced menu edits one, owner 12-16): a copy that never
    // saves nor calls listeners; adopt() makes its values the real ones.
    void detach() { path_.clear(), listeners_.clear(); }
    bool sameValues(const Settings& o) const { return values_ == o.values_; }
    // Takes every value of `draft`, saves once and notifies "*".
    void adopt(const Settings& draft);

    // Platform facts used for the defaults.
    static bool handheldOrMobile();  // Steam Deck / Android: touch on by default

    Settings();

private:
    void buildTable();
    bool valid(const std::string& key, const std::string& value) const;
    void notify(const std::string& key);

    std::vector<Option> options_;
    std::map<std::string, std::string> defaults_;
    std::map<std::string, std::string> values_;
    std::string path_;
    std::vector<Listener> listeners_;
    bool batching_ = false;
};

Settings& settings();

}  // namespace gd00
