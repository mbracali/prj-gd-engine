// SPDX-License-Identifier: LicenseRef-GDE-PolyForm-NC-1.0.0-plus-terms
// Guitar Dream Engine, https://github.com/mbracali/prj-gd-engine. See LICENSE and LICENSE-ADDITIONAL-TERMS.md.
#include "ui/rb_char_preview.h"

#include <SDL3/SDL.h>

#include <algorithm>
#include <vector>

#include "char/char_driver.h"
#include "char/char_objects.h"
#include "char/character.h"
#include "char/deform.h"
#include "game/band.h"
#include "render/band_view.h"
#include "render/canvas.h"
#include "render/char_skin.h"
#include "render/renderer.h"
#include "render/ui_view.h"
#include "ui/ui_manager.h"

namespace ui {

int RbCharPreview::total_ = 0;
RbCharPreview* RbCharPreview::last_ = nullptr;
bool RbCharPreview::hidden = false;

RbCharPreview::RbCharPreview() = default;
RbCharPreview::~RbCharPreview() {
    if (last_ == this) last_ = nullptr;
}

SDL_Surface* RbCharPreview::readSkin(const std::string& tex) { return ch_ && view_ ? view_->skin().read(*ch_, tex) : nullptr; }

void RbCharPreview::clear() {
    ch_.reset();
    has_ = false;
}

bool RbCharPreview::set(UiManager& ui, const Look& look) {
    if (has_ && look == look_) return ch_ != nullptr;
    look_ = look, has_ = true, ch_.reset();
    const std::string inst = look.instrument == "bass" ? "guitar" : look.instrument;
    const std::string base = "char/" + look.gender + "/gen/" + look.gender + "_" + inst + ".milo_xbox";
    std::vector<std::pair<std::string, std::string>> pieces(look.outfit.begin(), look.outfit.end());
    // The drum kit: the small club's [I: RB's practice space shows no kit].
    const auto outfits = Band::rbOutfitMilos(ui.data(), look.gender, look.instrument, pieces, "small_club");
    try {
        if (!clips_) clips_ = std::make_unique<chr::ClipLibrary>(ui.data());
        ch_ = std::make_unique<chr::Character>(ui.data(), base, *clips_, outfits);
    } catch (const std::exception& e) {
        SDL_Log("char preview: %s: %s", base.c_str(), e.what());
        return false;
    }
    Band::rbSkin(ui.data(), *ch_, nullptr, look.skin);
    Band::rbPatches(ui.data(), *ch_, look.patches);
    chr::applyDeform(*ch_, look.weight, look.height);
    // GD08-132: in the shell RB's main driver takes the shell clips
    // (char_objects.dta CharDriver main change_clips: anim/<gender>_<inst>
    // _shell.milo) and the shell character plays its "attitude" then its
    // "shell" group (RB 0x82842738 [C]); the port played the song's stand
    // clips, whose arm flags held the hands' IKs on with no strum / fret
    // driver playing (the strum hand raised to bone_pick_strum).
    // GD08_SHELLCLIPS_LEGACY=1: the stand group as before.
    if (chr::ClipDriver* d = ch_->mainDriver(); d && !SDL_getenv("GD08_SHELLCLIPS_LEGACY")) {
        const std::string shellInst = inst == "vocals" ? "vocal" : inst;
        chr::ClipSet* shell = clips_->get(base, "anim/" + look.gender + "_" + shellInst + "_shell.milo");
        // C26: Rock Band 2's shell clips (char/<gender>/anim/<inst>/shell/shell.milo) [C data: the disc].
        if (!shell) shell = clips_->get(base, "anim/" + shellInst + "/shell/shell.milo");
        if (shell && SDL_getenv("GD08_SHOTLOG"))
            for (const char* gname : {"shell", "attitude", "stand", "idle", "creator"})
                SDL_Log("char preview: shell group %s: %s", gname, shell->group(gname) ? "yes" : "no");
        if (shell) {
            if (scene::CharClipGroup* g = shell->group("shell"); g && !g->clips.empty()) {
                d->setClipSet(shell);
                scene::CharClipSamples* clip = look.attitude ? shell->nextMatching(*g, look.attitude) : nullptr;
                if (!clip) clip = shell->next(*g);
                if (clip) d->playClip(clip, 0);
                if (inst == "vocals") ch_->setDrawOnly("hands.grp", "mic.grp");
                return true;
            }
        }
    }
    // The main driver's stand group (a drummer's sit), a clip with the
    // attitude's flag if one has it [I: the shell's attitude groups].
    if (chr::ClipDriver* d = ch_->mainDriver(); d && d->clipSet())
        if (scene::CharClipGroup* g = d->clipSet()->group(inst == "drum" ? "sit" : "stand")) {
            scene::CharClipSamples* clip = look.attitude ? d->clipSet()->nextMatching(*g, look.attitude) : nullptr;
            if (!clip) clip = d->clipSet()->next(*g);
            if (clip) d->playClip(clip, 0);
        }
    if (inst == "vocals") ch_->setDrawOnly("hands.grp", "mic.grp");
    return true;
}

void RbCharPreview::poll(double dtMs) {
    if (!ch_) return;
    const float dt = float(std::clamp(dtMs, 0.0, 100.0) / 1000.0);
    clock_ += dt;
    chr::RigContext ctx;
    ctx.beat = clock_ * 2.0, ctx.dBeats = dt * 2.0f, ctx.dSeconds = dt, ctx.seconds = clock_;
    ch_->poll(ctx);
}

int RbCharPreview::draw(UiManager& ui, gfx::UiView& v, const scene::Xfm& at, const std::string& environ) {
    if (!ch_ || hidden || ui.headless() || !ui.sceneCache()) return 0;
    if (!view_) view_ = std::make_unique<BandView>(*ui.sceneCache());
    ch_->setXfm(at);
    gfx::Renderer& r = ui.canvas().renderer();
    ui.canvas().flush();
    int vx, vy, vw, vh;
    r.pictureRect(vx, vy, vw, vh);
    r.materials().setFrame(v.camera(), environ.empty() ? v.environment() : v.environment(environ), vw, vh);
    view_->resetStats();
    view_->drawCharacter(r.materials(), *ch_, v.camera(), false);
    ui.keepDepthOnce();
    total_ += view_->meshesDrawn();
    last_ = this;
    return view_->meshesDrawn();
}

}  // namespace ui
