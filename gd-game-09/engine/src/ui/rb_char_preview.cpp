// SPDX-License-Identifier: LicenseRef-GDE-PolyForm-NC-1.0.0-plus-terms
// Guitar Dream Engine, https://github.com/mbracali/prj-gd-engine. See LICENSE and LICENSE-ADDITIONAL-TERMS.md.
#include "ui/rb_char_preview.h"

#include <SDL3/SDL.h>

#include <algorithm>
#include <vector>

#include "char/char_driver.h"
#include "char/char_objects.h"
#include "char/character.h"
#include "char/clip.h"
#include "char/deform.h"
#include "data/game_data.h"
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
    std::string base = "char/" + look.gender + "/gen/" + look.gender + "_" + inst + ".milo_xbox";
    // RB2 names the singer's base <gender>_vocal.milo [C data: char/<gender>/gen] (as game/rb_band.cpp).
    if (inst == "vocals" && !ui.data().exists(base)) base = "char/" + look.gender + "/gen/" + look.gender + "_vocal.milo_xbox";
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
    // C47: the outfit pieces' colours (their OutfitConfigs' palettes, the
    // authored default indices), as the band's members (game/rb_band.cpp):
    // before, the menus' rockers drew every piece untinted (the creator's
    // two-colour guitar white, the jeans grey). GD09_PREVIEW_COLORS_LEGACY=1: not set.
    if (!SDL_getenv("GD09_PREVIEW_COLORS_LEGACY")) {
        std::vector<Band::RbPieceColors> cols;
        for (const auto& [cat, pc] : look.colors) cols.push_back({cat, pc.first, pc.second});
        Band::rbOutfitColors(ui.data(), *ch_, cols);
    }
    Band::rbPatches(ui.data(), *ch_, look.patches);
    chr::applyDeform(*ch_, look.weight, look.height);
    // GD09-132: in the shell RB's main driver takes the shell clips
    // (char_objects.dta CharDriver main change_clips: anim/<gender>_<inst>
    // _shell.milo) and the shell character plays its "attitude" then its
    // "shell" group (RB 0x82842738 [C]); the port played the song's stand
    // clips, whose arm flags held the hands' IKs on with no strum / fret
    // driver playing (the strum hand raised to bone_pick_strum).
    // GD09_SHELLCLIPS_LEGACY=1: the stand group as before.
    if (chr::ClipDriver* d = ch_->mainDriver(); d && !SDL_getenv("GD09_SHELLCLIPS_LEGACY")) {
        const std::string shellInst = inst == "vocals" ? "vocal" : inst;
        chr::ClipSet* shell = clips_->get(base, "anim/" + look.gender + "_" + shellInst + "_shell.milo");
        // C26: Rock Band 2's shell clips (char/<gender>/anim/<inst>/shell/shell.milo) [C data: the disc].
        if (!shell) shell = clips_->get(base, "anim/" + shellInst + "/shell/shell.milo");
        if (shell && SDL_getenv("GD09_SHOTLOG"))
            for (const char* gname : {"shell", "attitude", "stand", "idle", "creator"})
                SDL_Log("char preview: shell group %s: %s", gname, shell->group(gname) ? "yes" : "no");
        if (shell) {
            if (scene::CharClipGroup* g = shell->group("shell"); g && !g->clips.empty()) {
                d->setClipSet(shell);
                // C47 (GAP-060): the shell set's channels, bone_facing among
                // them (the shell clips' place and turn on the character's
                // spot, CharServoBone with the set's move_self), as the band's
                // tempo sets (game/rb_band.cpp C30). Before: not listed, the
                // rocker stood at the spot's origin unturned (the lobby's and
                // the creator's ~80 px right of the original, turned less).
                // GD09_SHELLFACING_LEGACY=1: not listed.
                static const bool facingLegacy = SDL_getenv("GD09_SHELLFACING_LEGACY") != nullptr;
                if (!facingLegacy) ch_->addSetChannels(d, shell);
                // The shell clips stand on the spot: their bone_facing (the
                // idles' -8.4 units, -7 deg) places and turns the rocker on it
                // (CharServoBone without move_self: the facing on the pelvis),
                // rather than moving the root by its deltas from where the
                // clip starts (which dropped that offset) [I: the original's
                // lobby / creator frames, round5/tour 07, 09].
                if (!facingLegacy && !SDL_getenv("GD09_SHELLFACING_DELTA")) ch_->setMoveSelf(false);
                if (SDL_getenv("GD09_SHOTLOG"))
                    SDL_Log("char preview: shell set move_self %d, facing channels %s", int(shell->data().moveSelf), ch_->moveSelf() ? "delta" : "absolute");
                scene::CharClipSamples* clip = look.attitude ? shell->nextMatching(*g, look.attitude) : nullptr;
                if (!clip) clip = shell->next(*g);
                if (clip) d->playClip(clip, 0);
                if (clip && SDL_getenv("GD09_SHOTLOG")) {
                    const scene::CharBonesSamples& fs = clip->full;
                    for (float t : {0.0f, 0.5f, 1.0f}) {
                        std::vector<float> v;
                        chr::sampleSet(fs, t, v);
                        for (size_t b = 0; b < fs.bones.size(); ++b)
                            if (fs.bones[b].name.rfind("bone_facing", 0) == 0 || fs.bones[b].name.rfind("bone_pelvis.pos", 0) == 0)
                                SDL_Log("char preview: %s t %.1f %s %.2f %.2f %.2f", clip->name.c_str(), double(t), fs.bones[b].name.c_str(),
                                        double(v[size_t(fs.offset[b])]), double(fs.bones[b].name.find("rotz") != std::string::npos ? 0 : v[size_t(fs.offset[b]) + 1]),
                                        double(fs.bones[b].name.find("rotz") != std::string::npos ? 0 : v[size_t(fs.offset[b]) + 2]));
                    }
                }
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

bool RbCharPreview::playGroup(const std::string& group) {
    if (!ch_ || group.empty()) return false;
    if (group == shotGroup_ && shotGroupFor_ == ch_.get()) return true;
    shotGroup_ = group, shotGroupFor_ = ch_.get();
    chr::ClipDriver* d = ch_->mainDriver();
    chr::ClipSet* set = d ? d->clipSet() : nullptr;
    if (!set) return false;
    scene::CharClipSamples* clip = nullptr;
    if (scene::CharClipGroup* g = set->group(group); g && !g->clips.empty()) {
        clip = look_.attitude ? set->nextMatching(*g, look_.attitude) : nullptr;
        if (!clip) clip = set->next(*g);
    }
    if (!clip) clip = set->clip(group);
    // Audit 3 rules 4 §2.2: in a shot the rocker's root stays at the shot's
    // target transform and the clip's facing does not turn it: tattoo_face_01
    // holds bone_facing.rotz -3.13 for its whole length, which turned the
    // rocker's back to the hair / heads cameras where the original shows the
    // face (r63/x/s2). The facing is taken from where the clip starts (delta),
    // so a constant facing places nothing [M: matches s2 with the delta].
    // GD09_SHOTFACING_LEGACY=1: the absolute facing (the lobby's) here too.
    static const bool shotFacingLegacy = SDL_getenv("GD09_SHOTFACING_LEGACY") != nullptr;
    if (!shotFacingLegacy) ch_->setMoveSelf(true);
    if (SDL_getenv("GD09_SHOTLOG")) SDL_Log("char preview: shot group %s -> %s", group.c_str(), clip ? clip->name.c_str() : "(none in the set)");
    if (clip) d->playClip(clip, 0);
    if (clip && SDL_getenv("GD09_SHOTLOG")) {
        const scene::CharBonesSamples& fs = clip->full;
        for (float t : {0.0f, 1.0f}) {
            std::vector<float> v;
            chr::sampleSet(fs, t, v);
            for (size_t b = 0; b < fs.bones.size(); ++b)
                if (fs.bones[b].name.rfind("bone_facing", 0) == 0 || fs.bones[b].name.rfind("bone_pelvis", 0) == 0)
                    SDL_Log("char preview: %s t %.1f %s %.2f", clip->name.c_str(), double(t), fs.bones[b].name.c_str(), double(v[size_t(fs.offset[b])]));
        }
    }
    return clip != nullptr;
}

void RbCharPreview::poll(double dtMs) {
    if (!ch_) return;
    const float dt = float(std::clamp(dtMs, 0.0, 100.0) / 1000.0);
    clock_ += dt;
    chr::RigContext ctx;
    ctx.beat = clock_ * 2.0, ctx.dBeats = dt * 2.0f, ctx.dSeconds = dt, ctx.seconds = clock_;
    ch_->poll(ctx);
}

int RbCharPreview::draw(UiManager& ui, gfx::UiView& v, const scene::Xfm& at, const std::string& environName) {
    if (!ch_ || hidden || ui.headless() || !ui.sceneCache()) return 0;
    if (!view_) view_ = std::make_unique<BandView>(*ui.sceneCache());
    ch_->setXfm(at);
    gfx::Renderer& r = ui.canvas().renderer();
    ui.canvas().flush();
    int vx, vy, vw, vh;
    r.pictureRect(vx, vy, vw, vh);
    r.materials().setFrame(v.camera(), environName.empty() ? v.environment() : v.environment(environName), vw, vh);
    view_->resetStats();
    // C54: the character's textures go through the menus' cache as they are
    // (Sharper Text and Sprites upscaling included). C47 turned the upscale
    // off here because it blacked out every texel of alpha 0 (the heads'
    // diffuse keep the skin overlay's mask in their alpha); C52's upscale
    // keeps the colour under zero alpha, and the creator's rendered head
    // skins are now the same with it (black texels 9.7 % vs 9.8 %, mean
    // difference 1.4 / 255: the upscale's sharpening).
    // GD09_PREVIEW_ENHANCE_OFF=1: the upscale off for the character (C47).
    gfx::SceneCache* cache = ui.sceneCache();
    const bool enhancing = cache->enhancing();
    static const bool enhanceOff = SDL_getenv("GD09_PREVIEW_ENHANCE_OFF") != nullptr;
    if (enhanceOff) cache->setEnhance(false);
    view_->drawCharacter(r.materials(), *ch_, v.camera(), false);
    cache->setEnhance(enhancing);
    ui.keepDepthOnce();
    total_ += view_->meshesDrawn();
    last_ = this;
    return view_->meshesDrawn();
}

}  // namespace ui
