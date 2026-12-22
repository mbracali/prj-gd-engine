// SPDX-License-Identifier: LicenseRef-GDE-PolyForm-NC-1.0.0-plus-terms
// Guitar Dream Engine, https://github.com/mbracali/prj-gd-engine. See LICENSE and LICENSE-ADDITIONAL-TERMS.md.
// Modified by YOUR NAME on 2026-11-07: new file, the online lobby's character preview.
#pragma once

#include <map>
#include <memory>
#include <string>

#include "net/online.h"

class Canvas;
class GameData;
namespace chr {
class Character;
class ClipLibrary;
}  // namespace chr
namespace gfx {
class SceneCache;
}
class BandView;

// The online lobby's preview: a character (outfit) holding a guitar (guitars.dta
// skin), drawn in its bind pose and turning slowly, in a rectangle of the 1280x720
// screen. It loads the way the band does (game/band.cpp assemble) and draws like
// the character viewer (render/char_view.cpp). Anything that fails to load turns
// the preview off for that look, with a note, and never stops the lobby.
// GD02_NOPREVIEW=1 turns it off altogether.
// Added by the online face-off mod; not part of the original project.
class LobbyPreview {
public:
    explicit LobbyPreview(const GameData& data);
    ~LobbyPreview();
    LobbyPreview(const LobbyPreview&) = delete;
    LobbyPreview& operator=(const LobbyPreview&) = delete;

    // Draws `look` in the rectangle (x, y, w, h) of the logical screen. An
    // empty outfit is the song's own look, which is not known in the lobby:
    // the rectangle says so instead. Returns false when nothing was drawn.
    bool draw(Canvas& canvas, const online::Look& look, float x, float y, float w, float h);

    // The guitar of `look` alone (the song's own default, sg, when it names
    // none), large and turning, in the rectangle. Returns false when nothing was drawn.
    bool drawGuitar(Canvas& canvas, const online::Look& look, float x, float y, float w, float h);

    bool disabled() const { return disabled_; }

private:
    struct Loaded {
        std::unique_ptr<chr::Character> character;
        std::string error;
    };
    Loaded& load(Canvas& canvas, const online::Look& look);
    void ensure(Canvas& canvas);
    void reset();

    const GameData& data_;
    bool disabled_ = false;
    std::unique_ptr<chr::ClipLibrary> clips_;
    std::unique_ptr<gfx::SceneCache> cache_;
    std::unique_ptr<BandView> view_;
    std::map<std::string, Loaded> loaded_;  // by outfit / guitar / skin
    struct Fit {
        float lo[3] = {-1, -1, -1}, hi[3] = {1, 1, 1};  // the guitar's bounding box
    };
    std::map<std::string, Fit> fits_;  // by guitar milo and skin
};
