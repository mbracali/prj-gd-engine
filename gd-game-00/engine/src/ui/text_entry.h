// SPDX-License-Identifier: LicenseRef-GDE-PolyForm-NC-1.0.0-plus-terms
// Guitar Dream Engine, https://github.com/mbracali/prj-gd-engine. See LICENSE and LICENSE-ADDITIONAL-TERMS.md.
#pragma once
// The text entry dialog (owner 12-17): a modal box with one text field and
// OK / CANCEL, used to name a band and to search the song list.
//
// Two ways to type, both always available:
//   - the keyboard: SDL text input while the field has focus (Enter = OK,
//     Esc = CANCEL);
//   - "digital" input for guitars, drum kits and gamepads: Up / Down (strum,
//     d-pad) cycle the letter under the cursor through letters, digits and
//     symbols, green confirms it and moves on, blue erases, red drops the
//     field's focus (then red again, or CANCEL, closes the dialog).
// The mouse: click the field to focus it, click OK / CANCEL.
#include <functional>
#include <memory>
#include <string>

namespace gd00 {

class App;
class Screen;

struct TextEntryOptions {
    std::string title;          // "NAME YOUR BAND"
    std::string subtitle;       // an optional line under the title
    std::string initial;        // the text already in the field
    std::string placeholder;    // shown greyed while the field is empty
    std::string okLabel = "OK";
    size_t maxLength = 24;      // in characters (UTF-8 aware)
    bool allowEmpty = false;    // OK with an empty field
    // OK: the final text (trimmed). The dialog closes itself afterwards.
    std::function<void(App&, const std::string&)> onOk;
    // CANCEL / Back: the dialog closes itself afterwards.
    std::function<void(App&)> onCancel;
    // Every edit (a search can filter as the player types). Optional.
    std::function<void(App&, const std::string&)> onChange;
};

// A non-opaque modal Screen: push it with app.push(...).
std::unique_ptr<Screen> makeTextEntryScreen(App& app, TextEntryOptions opt);

}  // namespace gd00
