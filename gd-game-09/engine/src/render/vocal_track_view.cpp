// SPDX-License-Identifier: LicenseRef-GDE-PolyForm-NC-1.0.0-plus-terms
// Guitar Dream Engine, https://github.com/mbracali/prj-gd-engine. See LICENSE and LICENSE-ADDITIONAL-TERMS.md.
#include "render/vocal_track_view.h"

#include <SDL3/SDL.h>

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <cstring>

#include "game/chart.h"
#include "game/vocal_player.h"
#include "render/anim_rate.h"
#include "render/rb_hud_view.h"
#include "render/rb_prop_anim.h"
#include "render/canvas.h"
#include "render/draw_order.h"
#include "render/particles.h"
#include "render/renderer.h"
#include "render/text_layout.h"
#include "scene/milo.h"
#include "scene/ui_objects.h"
#include "scene/world_objects.h"

namespace {

// Card C42: 2.5 s from the now bar to the right fade gives the original's
// scroll, 373 px a second at 1280 x 720 (10 syllable starts; before: 3.2 s [I],
// 292 px a second) [captures b4]. GD09_VOXSCROLL_LEGACY=1: 3.2 s.
const float kAheadMs = SDL_getenv("GD09_VOXSCROLL_LEGACY") ? 3200.0f : 2500.0f;
constexpr float kNowX = 0.18f;     // the now line, a share of the width [I]

}  // namespace

void VocalTrackView::draw2d(Canvas& c, const VocalTrack& track, const VocalPlayer& judge, const State& s) {
    notesDrawn_ = lyricsDrawn_ = 0;
    const float W = kScreenW * s.scale, x0 = (kScreenW - W) * 0.5f;
    const float top = s.screenTop + 18, h = 150 * s.scale, nowX = x0 + W * kNowX;
    const float pxPerMs = (W * (1 - kNowX)) / kAheadMs;
    // The band.
    c.fillRect(x0, top, W, h, {8, 10, 24, 170});
    c.fillRect(x0, top, W, 2, {120, 140, 200, 200});
    c.fillRect(x0, top + h - 2, W, 2, {120, 140, 200, 200});
    // The pitch range: the notes of the phrases in view, at least an octave [I].
    int lo = 127, hi = 0;
    for (const VocalNote& n : track.notes) {
        if (n.ms + n.durationMs < s.t - 1000) continue;
        if (n.ms > s.t + kAheadMs + 1000) break;
        if (n.unpitched) continue;
        lo = std::min(lo, n.pitch), hi = std::max(hi, n.pitch);
    }
    if (lo > hi) lo = 55, hi = 67;
    const float mid = 0.5f * float(lo + hi);
    const float span = std::max(12.0f, float(hi - lo) + 4.0f);
    auto yOf = [&](float pitch) { return top + h * 0.5f - (pitch - mid) / span * (h - 24); };
    auto xOf = [&](float ms) { return nowX + (ms - s.t) * pxPerMs; };
    // Phrase markers.
    const int cur = judge.phraseAt(s.t);
    for (size_t i = 0; i < track.phrases.size(); ++i) {
        const VocalPhrase& p = track.phrases[i];
        if (p.endMs < s.t - 1000) continue;
        if (p.startMs > s.t + kAheadMs) break;
        const float xs = xOf(p.startMs);
        if (xs >= x0 && xs <= x0 + W) c.fillRect(xs, top + 4, 2, h - 8, {90, 100, 140, 160});
    }
    // The notes: tubes at their pitch; talkies as hollow bars on the centre line.
    for (const VocalNote& n : track.notes) {
        if (n.ms + n.durationMs < s.t - 1000) continue;
        if (n.ms > s.t + kAheadMs) break;
        float xa = std::max(x0, xOf(n.ms)), xb = std::min(x0 + W, xOf(n.ms + std::max(n.durationMs, 60.0f)));
        if (xb <= xa) continue;
        const bool od = n.phrase >= 0 && size_t(n.phrase) < track.phrases.size() && track.phrases[size_t(n.phrase)].overdrive;
        const SDL_Color col = od ? SDL_Color{240, 200, 70, 230} : SDL_Color{70, 190, 255, 230};
        if (n.unpitched) {
            const float y = top + h * 0.5f;
            c.fillRect(xa, y - 7, xb - xa, 2, col);
            c.fillRect(xa, y + 5, xb - xa, 2, col);
        } else {
            const float y = yOf(float(n.pitch));
            c.fillRect(xa, y - 6, xb - xa, 12, col);
        }
        ++notesDrawn_;
    }
    // The now line and the singer's arrow (octave-folded to the target).
    c.fillRect(nowX - 1, top, 3, h, {230, 230, 240, 220});
    if (s.voicePitch >= 0 && s.loudness > 0.01f) {
        float p = s.voicePitch;
        const float target = judge.targetPitch(s.t);
        if (target >= 0) {
            while (p - target > 6) p -= 12;
            while (target - p > 6) p += 12;
        } else {
            while (p > float(hi) + 6) p -= 12;
            while (p < float(lo) - 6) p += 12;
        }
        const float y = std::clamp(yOf(p), top + 6, top + h - 6);
        const bool on = target >= 0 && std::fabs(p - target) < 1.5f;
        const SDL_Color ac = on ? SDL_Color{120, 255, 120, 255} : SDL_Color{255, 255, 255, 230};
        for (int k = 0; k < 8; ++k) c.fillRect(nowX - 16 + float(k) * 2, y - float(8 - k), 2, float(2 * (8 - k)), ac);
    }
    // The phrase meter (the share sung of the phrase so far) [I: its look].
    if (cur >= 0) {
        const float share = judge.sungShare(cur);
        c.fillRect(x0 + 10, top + h - 14, 120, 8, {40, 40, 60, 200});
        c.fillRect(x0 + 10, top + h - 14, 120 * share, 8, {120, 220, 120, 230});
    }
    // Lyrics: the phrase being sung (or the next), then the one after it.
    int first = cur;
    if (first < 0)
        for (size_t i = 0; i < track.phrases.size(); ++i)
            if (track.phrases[i].startMs > s.t) {
                first = int(i);
                break;
            }
    float ly = top + h + 6;
    for (int k = 0; k < 2 && first >= 0 && size_t(first + k) < track.phrases.size(); ++k) {
        const VocalPhrase& ph = track.phrases[size_t(first + k)];
        if (ph.firstNote < 0) continue;
        // Width first, to centre it.
        std::string line;
        for (int i = ph.firstNote; i <= ph.lastNote; ++i) {
            const VocalNote& n = track.notes[size_t(i)];
            if (n.text.empty() || n.text == "+") continue;
            line += n.text + (n.joinNext ? "" : " ");
        }
        const float scale = k == 0 ? 2.0f : 1.5f, g = 8 * scale;
        float x = x0 + W * 0.5f - float(line.size()) * g * 0.5f;
        for (int i = ph.firstNote; i <= ph.lastNote; ++i) {
            const VocalNote& n = track.notes[size_t(i)];
            if (n.text.empty() || n.text == "+") continue;
            const std::string w = n.text + (n.joinNext ? "" : " ");
            const bool sung = k == 0 && n.ms <= s.t;
            const SDL_Color col = k == 0 ? (sung ? SDL_Color{110, 200, 255, 255} : SDL_Color{240, 240, 245, 255}) : SDL_Color{150, 150, 165, 230};
            c.text(x, ly, scale, col, w);
            x += float(w.size()) * g;
            ++lyricsDrawn_;
        }
        ly += g + 6;
    }
    // The phrase rating.
    if (s.lastRating && s.t - s.lastRatingMs < 1200) c.textCentered(nowX + 150, top + 12, 2.5f, {255, 230, 120, 255}, s.lastRating);
}

VocalTrackView::VocalTrackView() = default;
VocalTrackView::~VocalTrackView() = default;

const scene::Object* VocalTrackView::obj(const std::string& name) const { return vox_ ? vox_->find(name) : nullptr; }

void VocalTrackView::release() {
    tubeMesh_.reset(), textDrawer_.reset();
    fuse_.reset(), fusePr_.reset(), tubeWidth_ = -1, fuseFrame_ = -1;  // card C49
    scoringSeen_ = spotSeen_ = deploySeen_ = spotPhrase_ = -1;
    lib_ = nullptr, cache_ = nullptr, tried_ = false, milo_ = nullptr, vox_ = nullptr, panel_ = nullptr;
    pose_.clear(), panelConfig_.clear();
    introFrame_ = -1, warningSeen_ = -1, warningAtMs_ = -1e30f, tambSeen_ = -1;
    tasks_.clear(), animFrame_.clear(), texts_.clear(), labelColors_.clear();
    lastMs_ = -1e30f, introShown_ = introHidden_ = soloSeen_ = false, feedbackSeenMs_ = -1e30f;
    for (gfx::TargetId* t : {&fadeT0_, &fadeT1_})
        if (*t && fadeDev_) fadeDev_->destroyTarget(*t), *t = {};
    fadeW_ = fadeH_ = 0;
}

void VocalTrackView::draw(Canvas& c, const VocalTrack& track, const VocalPlayer& judge, const State& s) {
    if (s.milos != lib_ || s.cache != cache_) {  // a new song's library: load again
        release();
        lib_ = s.milos, cache_ = s.cache;
    }
    static const bool legacy = SDL_getenv("GD09_VOCALS_LEGACY") != nullptr;  // the 2D stand-in (before C10)
    if (!tried_ && lib_ && cache_ && !legacy) tried_ = true, load(*lib_);
    // Card C42: retracted (not drawn) before its play_intro: the original
    // draws no HUD, vocal track included, during the band intro [captures
    // b4: the track swings in at song 0.10 .. 0.69 s]. GD09_VOXINTRO_LEGACY=1:
    // always drawn, no swing.
    static const bool introLegacy = SDL_getenv("GD09_VOXINTRO_LEGACY") != nullptr;
    if (!introLegacy && s.introAtMs > -1e29f && s.t < s.introAtMs) return;
    if (!vox_) return draw2d(c, track, judge, s);
    hud_ = s.hud, tempo_ = s.tempo;
    drive(track, judge, s);
    // Card C48: the left edge's fade. The original fades the whole track
    // (rails, lane, tubes, lyrics, markers) to transparent toward the left
    // edge [captures b4: measured on the rails, fadeX0_ .. fadeX1_]. The
    // track is drawn twice, into a target cleared black (its colour C) and
    // one cleared white (C + T, T what it lets through of the picture);
    // T = the second minus the first; then the picture times lerp(1, T, f)
    // plus C times f, f the ramp by x: the track over the picture faded by
    // f. GD09_VOXFADE_LEGACY=1: drawn straight onto the picture.
    static const bool fadeLegacy = SDL_getenv("GD09_VOXFADE_LEGACY") != nullptr;
    gfx::Renderer& r = c.renderer();
    gfx::RenderDevice& dev = r.device();
    int px, py, pw, ph;
    dev.currentViewport(px, py, pw, ph);
    if (!fadeLegacy && pw > 0 && ph > 0 && (fadeW_ != pw || fadeH_ != ph || !fadeT0_)) {
        for (gfx::TargetId* t : {&fadeT0_, &fadeT1_})
            if (*t) dev.destroyTarget(*t), *t = {};
        std::string err;
        fadeT0_ = dev.createTarget(gfx::TargetDesc{pw, ph, true, gfx::TargetFormat::RGBA8}, err);
        fadeT1_ = dev.createTarget(gfx::TargetDesc{pw, ph, true, gfx::TargetFormat::RGBA8}, err);
        fadeDev_ = &dev, fadeW_ = pw, fadeH_ = ph;
        if (!fadeT0_ || !fadeT1_) SDL_Log("RB vocals: fade targets %dx%d: %s (drawn straight)", pw, ph, err.c_str());
    }
    if (fadeLegacy || !fadeT0_ || !fadeT1_) {
        drawScene(c, track, judge, s);
        return;
    }
    c.flush();
    const gfx::TargetId prev = dev.currentTarget();
    const float black[4] = {0, 0, 0, 1}, white[4] = {1, 1, 1, 1};
    for (int pass = 0; pass < 2; ++pass) {
        dev.setTarget(pass == 0 ? fadeT0_ : fadeT1_);
        dev.clear(pass == 0 ? black : white, true);
        drawScene(c, track, judge, s);
        c.flush();
    }
    // The picture rows of the target (stored bottom-up): v from 1 at the top.
    auto quad = [&](float x0, float x1, float a0, float a1, bool rgbRamp, std::vector<Vertex>& out) {
        auto vx = [&](float x, float y, float a) {
            const uint8_t k = uint8_t(std::lround(std::clamp(a, 0.0f, 1.0f) * 255.0f));
            Vertex v{x, y, 0, x / kScreenW, fadeFlipV_ ? 1.0f - y / kScreenH : y / kScreenH, rgbRamp ? k : uint8_t(255), rgbRamp ? k : uint8_t(255), rgbRamp ? k : uint8_t(255), k};
            out.push_back(v);
        };
        vx(x0, 0, a0), vx(x1, 0, a1), vx(x1, kScreenH, a1);
        vx(x0, 0, a0), vx(x1, kScreenH, a1), vx(x0, kScreenH, a0);
    };
    std::vector<Vertex> full;
    quad(0, kScreenW, 1, 1, false, full);
    // T into the white pass's target: it minus the black pass's.
    c.draw(full.data(), full.size(), int(dev.targetTexture(fadeT0_).id), Blend::Subtract);
    c.flush();
    dev.setTarget(prev);
    dev.setViewport(px, py, pw, ph);
    if (static bool once = false; !once) {
        once = true;
        if (const char* e = SDL_getenv("GD09_VOXFADE_X")) std::sscanf(e, "%f,%f", &fadeX0_, &fadeX1_);
    }
    std::vector<Vertex> ramp;
    quad(0, fadeX0_, 0, 0, true, ramp), quad(fadeX0_, fadeX1_, 0, 1, true, ramp), quad(fadeX1_, kScreenW, 1, 1, true, ramp);
    c.draw(ramp.data(), ramp.size(), int(dev.targetTexture(fadeT1_).id), Blend::Multiply);
    c.flush();
    ramp.clear();
    quad(0, fadeX0_, 0, 0, false, ramp), quad(fadeX0_, fadeX1_, 0, 1, false, ramp), quad(fadeX1_, kScreenW, 1, 1, false, ramp);
    c.draw(ramp.data(), ramp.size(), int(dev.targetTexture(fadeT0_).id), Blend::Add);
    c.flush();
}

// ---- Card C48: the VocalTrackDir's triggers and anims (as RbHudView's) ----

scene::Directory* VocalTrackView::sub(const std::string& name) const {
    if (!vox_) return nullptr;
    for (const auto& [owner, d] : vox_->subdirs)
        if (owner == name && d) return d.get();
    return nullptr;
}

bool VocalTrackView::trigger(const scene::Directory* d, const std::string& name, float nowMs) {
    const scene::Object* o = d ? d->get(name) : nullptr;
    const scene::EventTrigger* t = o ? o->as<scene::EventTrigger>() : nullptr;
    if (!t) return false;
    trigger(*t, nowMs);
    return true;
}

namespace {
bool isPropAnimObj(const scene::Object* o) { return o && o->cls == "PropAnim"; }
// A PropAnim's range end; card C48: a record whose range end is 0 runs to
// its last key (streak_meter_flip.anim, keys to 21: phrase_feedback.trig's
// flip of the streak meter's disc away and back) [I, as RbHudView's
// mtv_overlay fade.anim].
float propEnd(const scene::Object& a) {
    std::vector<rbprop::KeySet> sets;
    float end = 0;
    rbprop::parse(a.record, sets, &end);
    if (!std::isfinite(end)) end = 0;
    if (end <= 0)
        for (const rbprop::KeySet& k : sets)
            for (const rbprop::Key& key : k.keys) end = std::max(end, key.frame);
    return end;
}
}  // namespace

void VocalTrackView::trigger(const scene::EventTrigger& t, float nowMs) {
    const scene::Directory* d = t.dir;
    if (!d) return;
    static const bool log = SDL_getenv("GD09_VOXLOG") != nullptr;
    for (const auto& a : t.anims) {
        const scene::Object* anim = a.anim.empty() ? nullptr : d->resolve(a.anim);
        if (!anim) continue;
        float from = 0, to = isPropAnimObj(anim) ? propEnd(*anim) : gfx::ScenePose::endFrame(anim);
        int type = 0;
        if (a.enable) {
            from = a.start, to = a.end;
            if (a.type == "loop") type = 1;
            if (a.type == "dest") {
                auto it = animFrame_.find(anim);
                from = it != animFrame_.end() ? it->second : a.end;
            }
        }
        const float len = std::fabs(to - from);
        const float scale = a.enable && a.period > 0 ? (len > 0 ? len / (a.period * 30.0f) : 1.0f) : (a.scale != 0 ? std::fabs(a.scale) : 1.0f);
        if (log)
            SDL_Log("RB vocals %.0f: %s/%s anim %s %.1f..%.1f type %s scale %.2f delay %.2f", double(nowMs), d->name.c_str(), t.name.c_str(), a.anim.c_str(), double(from),
                    double(to), a.type.c_str(), double(scale), double(a.delay));
        animate(anim, from, to, type, scale, nowMs + std::max(0.0f, a.delay) * 1000.0f, a.period > 0 ? gfx::k30Fps : int(a.rate));
    }
    for (const auto& n : t.shows)
        if (const scene::Object* o = d->resolve(n)) pose_.setShowing(o, true);
    for (const auto& [name, delay] : t.hideDelays)
        if (const scene::Object* o = d->resolve(name)) {
            if (delay <= 0) pose_.setShowing(o, false);
            else animate(o, 0, 0, 2, 1, nowMs + delay * 1000.0f);
        }
    for (const std::string& e : t.proxyEvents)
        if (const scene::Object* o = !e.empty() ? d->get(e) : nullptr)
            if (auto* next = o->as<scene::EventTrigger>(); next && next != &t) trigger(*next, nowMs);
}

void VocalTrackView::animate(const scene::Object* anim, float from, float to, int type, float scale, float startMs, int rate) {
    tasks_.erase(std::remove_if(tasks_.begin(), tasks_.end(), [&](const Task& k) { return k.anim == anim && k.type != 2; }), tasks_.end());
    Task k;
    k.anim = anim, k.from = from, k.to = to, k.type = type, k.scale = scale, k.t0 = startMs, k.rate = rate;
    tasks_.push_back(k);
    if (type != 2 && startMs <= lastMs_ + 0.5f) setFrame(anim, from);
}

void VocalTrackView::setFrame(const scene::Object* anim, float frame) {
    if (!anim) return;
    animFrame_[anim] = frame;
    if (isPropAnimObj(anim)) {
        RbHudView::applyPropAnimTo(*anim, frame, pose_, &labelColors_, nullptr, nullptr);
    } else if (auto* g = anim->as<scene::Group>()) {
        for (const std::string& n : g->objects)
            if (const scene::Object* o = g->dir ? g->dir->resolve(n) : nullptr; o && o != g)
                if (isPropAnimObj(o) || o->as<scene::Group>() || o->as<scene::TransAnim>() || o->as<scene::MatAnim>() || o->as<scene::AnimFilter>() ||
                    o->as<scene::MeshAnim>())
                    setFrame(o, frame);
    } else {
        pose_.setFrame(anim, frame);
    }
}

void VocalTrackView::runTasks(float nowMs) {
    for (size_t k = 0; k < tasks_.size();) {
        const Task t = tasks_[k];
        if (nowMs < t.t0) {
            ++k;
            continue;
        }
        if (t.type == 2) {
            pose_.setShowing(t.anim, false);
            tasks_.erase(tasks_.begin() + long(k));
            continue;
        }
        const float run = float(gfx::animFrames(t.rate, t.t0, nowMs, tempo_)) * t.scale;
        const float len = t.to - t.from;
        bool done = false;
        float f;
        if (t.type == 1 && std::fabs(len) > 1e-4f) f = t.from + std::fmod(run, std::fabs(len)) * (len < 0 ? -1.0f : 1.0f);
        else if (run >= std::fabs(len)) f = t.to, done = true;
        else f = t.from + run * (len < 0 ? -1.0f : 1.0f);
        setFrame(t.anim, f);
        if (done) tasks_.erase(tasks_.begin() + long(k));
        else ++k;
    }
    lastMs_ = nowMs;
}

// What drives the VocalTrackDir's own elements each frame (card C48).
void VocalTrackView::drive(const VocalTrack& track, const VocalPlayer& judge, const State& s) {
    const float now = s.t;
    if (s.t < lastMs_ - 1000)
        tasks_.clear(), introShown_ = introHidden_ = soloSeen_ = false, feedbackSeenMs_ = -1e30f, scoringSeen_ = spotSeen_ = deploySeen_ = spotPhrase_ = -1, fuse_.reset();  // a restart
    if (lastMs_ < -1e29f) {
        // The panel's reset for the nested ones and the flip at rest.
        for (const char* n : {"player_intro", "player_feedback", "tambourine_smasher"}) trigger(sub(n), "reset.trig", now);
        setFrame(obj("streak_meter_flip.anim"), 0);
        lastMs_ = now;
    }
    // player_intro (player_intro.dta, as the gem tracks' player_intro_0N):
    // icon.lbl the instrument's letter ("V"), player_name.lbl the name;
    // intro.trig (pop.anim 0 -> 10) with the band's labels, hide.trig 2 s
    // later [C data; captures b4: "Player 4" and the mic at (640, 12 / 40)
    // pop in at song 0.02, out at 2.1 - 2.26 s]. GD09_VOXLABEL_LEGACY=1: none.
    static const bool labelLegacy = SDL_getenv("GD09_VOXLABEL_LEGACY") != nullptr;
    const float labelAt = s.labelAtMs > -1e29f ? s.labelAtMs : s.introAtMs;
    if (scene::Directory* pi = sub("player_intro"); pi && !labelLegacy && labelAt > -1e29f) {
        if (const scene::Object* o = pi->get("icon.lbl")) texts_[o] = "V";
        if (const scene::Object* o = pi->get("player_name.lbl")) texts_[o] = s.playerName;
        if (!introShown_ && now >= labelAt + 10) introShown_ = true, trigger(pi, "intro.trig", labelAt + 10);
        if (introShown_ && !introHidden_ && now >= labelAt + 2000) introHidden_ = true, trigger(pi, "hide.trig", labelAt + 2000);
    }
    // phrase_feedback.trig with each phrase's rating (phrase_feedback.tnm,
    // streak_meter_flip.anim: the streak meter's disc flips away under the
    // rating and back) [C data].
    if (s.lastRating && s.lastRatingMs != feedbackSeenMs_ && s.lastRatingMs <= now) {
        feedbackSeenMs_ = s.lastRatingMs;
        if (!SDL_getenv("GD09_VOXFLIP_LEGACY")) trigger(vox_, "phrase_feedback.trig", s.lastRatingMs);
    }
    // The tambourine section's percentage box: player_feedback (setup_vocal.trig
    // shows tamb_Background.mesh; solo_start.trig, solo_percent.txt "N%",
    // solo_end.trig) [C data: player_feedback.dta; captures b4: "0%" in a
    // box at x 430 .. 520, y ~190 through the section].
    if (scene::Directory* pf = sub("player_feedback"); pf && !SDL_getenv("GD09_VOXPCT_LEGACY")) {
        int hits = 0, passed = 0;
        bool in = false;
        {
            float first = -1, last = -1;
            auto close = [&](float a, float b) {
                if (a >= 0 && now >= a - 2600 && now <= b + 500) in = true;
            };
            for (const Percussion& p : track.percussion) {
                if (!p.shown) continue;
                if (first < 0 || p.ms - last > 4000) close(first, last), first = p.ms;
                last = p.ms;
            }
            close(first, last);
            for (size_t i = 0; i < track.percussion.size(); ++i) {
                const Percussion& p = track.percussion[i];
                if (!p.shown || p.ms > now || p.ms < now - 30000) continue;
                ++passed, hits += judge.percussionHit(i) ? 1 : 0;
            }
        }
        if (in && !soloSeen_) {
            trigger(pf, "reset.trig", now), trigger(pf, "setup_vocal.trig", now), trigger(pf, "solo_start.trig", now);
        }
        if (!in && soloSeen_) trigger(pf, "solo_end.trig", now);
        if (in) {
            const int pct = passed ? hits * 100 / passed : 0;
            if (const scene::Object* txt = pf->get("solo_percent.txt")) texts_[txt] = std::to_string(pct) + "%";
            // Audit 3 batch 4 (rules3 3): frame p x 0.1 (GD09_SOLOFRAME_LEGACY=1: p / 100 x end_frame).
            static const bool frameLegacy = SDL_getenv("GD09_SOLOFRAME_LEGACY") != nullptr;
            if (const scene::Object* g = pf->get("percent_growth.tnm")) setFrame(g, frameLegacy ? float(pct) / 100.0f * gfx::ScenePose::endFrame(g) : float(pct) * 0.1f);
        }
        soloSeen_ = in;
    }
    driveSinging(track, judge, s);
    runTasks(now);
}

// Card C49: the singing effects, from the VocalTrackDir's own objects [C
// data: the triggers and the PropAnims' keys]:
//  - scoring.trig / scoring_stop.trig while the singer is on the target's
//    pitch (within the judge's pitch_margin): tube_fade.anim, the tubes'
//    materials (3d_tube_pitched / _spotlight / _nonpitched_tube /
//    _nonpitched_tube_spotlight.mat) colour 0.64 -> 1 over frames 0 .. 20;
//  - pitch_arrow.anim on pitch_arrow_glow.mat: frame -1 hidden, 0 red,
//    0.5 yellow, 1 green [I: the frame is the closeness, 1 on the target,
//    0.5 at the margin, 0 at twice it; 2 .. 3 unused here];
//  - spotlight_start.trig / spotlight_stop.trig through an Overdrive phrase
//    (pitch_fuse_colors.anim, the trail's colours green -> gold), then
//    spotlight_phrase_success.trig or spotlight_fail.trig on its result
//    (finishPhrase's capture rule);
//  - tube.anim, 3d_tube_spotlight.mat's texture tube_4 .. tube_1 over 0 .. 1:
//    the Overdrive phrase's sung share [I];
//  - deploy.trig / stop_deploy.trig with the vocalist's Overdrive.
// GD09_VOXFX_LEGACY=1: none of them.
void VocalTrackView::driveSinging(const VocalTrack& track, const VocalPlayer& judge, const State& s) {
    static const bool legacy = SDL_getenv("GD09_VOXFX_LEGACY") != nullptr;
    if (legacy || !vox_) return;
    static const bool log = SDL_getenv("GD09_VOXLOG") != nullptr;
    const float now = s.t;
    const float target = judge.targetPitch(now);
    const bool voice = s.voicePitch >= 0 && s.loudness > 0.01f;
    pitchErr_ = 1e9f;
    if (voice && target >= 0) {
        float p = s.voicePitch;
        while (p - target > 6) p -= 12;
        while (target - p > 6) p += 12;
        pitchErr_ = p - target;
    }
    const float margin = std::max(0.1f, judge.pitchMargin());
    const int scoring = std::fabs(pitchErr_) <= margin ? 1 : 0;
    if (scoring != scoringSeen_) {
        // The first frame starts at rest (frame 0, the 0.64 grey).
        if (scoringSeen_ >= 0 || scoring) trigger(vox_, scoring ? "scoring.trig" : "scoring_stop.trig", now);
        else setFrame(obj("tube_fade.anim"), 0);
        if (log) SDL_Log("RB vocals %.0f: scoring %d (err %.2f)", double(now), scoring, double(pitchErr_));
        scoringSeen_ = scoring;
    }
    // Pitch_fuse.anim's keys peak at 0 (emit_rate, the flare's size) and
    // fall to nothing at -1 / 1 [C data]: the signed miss over twice the
    // margin, -1 without a voice or a target [I].
    fuseFrame_ = !voice || pitchErr_ > 1e8f ? -1.0f : std::clamp(pitchErr_ / (2.0f * margin), -1.0f, 1.0f);
    if (const scene::Object* a = obj("pitch_arrow.anim")) {
        float f = -1;
        if (voice) f = pitchErr_ > 1e8f ? 0.0f : std::clamp(1.0f - std::fabs(pitchErr_) / (2.0f * margin), 0.0f, 1.0f);
        setFrame(a, f);
    }
    // The Overdrive phrase at the now bar.
    int ph = judge.phraseAt(now);
    const bool odPhrase = ph >= 0 && size_t(ph) < track.phrases.size() && track.phrases[size_t(ph)].overdrive;
    const int spot = odPhrase ? 1 : 0;
    if (spot != spotSeen_) {
        if (spotSeen_ >= 0 || spot) trigger(vox_, spot ? "spotlight_start.trig" : "spotlight_stop.trig", now);
        else setFrame(obj("pitch_fuse_colors.anim"), 0);
        spotSeen_ = spot;
    }
    if (odPhrase) spotPhrase_ = ph;
    if (spotPhrase_ >= 0 && !odPhrase && judge.phraseRated(spotPhrase_)) {
        const bool ok = judge.phraseCaptured(spotPhrase_);
        trigger(vox_, ok ? "spotlight_phrase_success.trig" : "spotlight_fail.trig", now);
        if (log) SDL_Log("RB vocals %.0f: Overdrive phrase %d %s", double(now), spotPhrase_, ok ? "captured" : "failed");
        spotPhrase_ = -1;
    }
    if (const scene::Object* a = obj("tube.anim")) setFrame(a, odPhrase ? std::clamp(judge.sungShare(ph), 0.0f, 1.0f) : 0.0f);
    const int dep = s.overdriveActive ? 1 : 0;
    if (dep != deploySeen_) {
        if (deploySeen_ >= 0 || dep) trigger(vox_, dep ? "deploy.trig" : "stop_deploy.trig", now);
        deploySeen_ = dep;
    }
}

void VocalTrackView::drawLabel(gfx::MaterialRenderer& mr, const scene::Object& o) {
    const auto* l = o.as<scene::BandLabel>();
    if (!l || !hud_) return;
    std::string str = l->text;
    if (auto it = texts_.find(&o); it != texts_.end()) str = it->second;
    if (str.empty()) return;
    RbHudView::LabelLayout ll;
    if (!hud_->layoutLabel(o, str, ll) || !ll.layout) return;
    if (auto it = labelColors_.find(&o); it != labelColors_.end()) ll.rgb = it->second;
    setEnv(mr);
    if (!textDrawer_) textDrawer_ = std::make_unique<gfx::TextDrawer>(*cache_);
    const float rgb[3] = {ll.rgb[0], ll.rgb[1], ll.rgb[2]};
    textDrawer_->draw(mr, &o, *ll.font, *ll.layout, gfx::toMat4(scene::compose(ll.fit, pose_.world(&o))), rgb);
}

namespace {
// The last key frame of a TransAnim / MatAnim (its own keys).
float animEnd(const scene::Object* o) {
    float e = 0;
    if (!o) return e;
    if (auto* t = o->as<scene::TransAnim>()) {
        for (const auto& k : t->rotKeys) e = std::max(e, k.frame);
        for (const auto& k : t->transKeys) e = std::max(e, k.frame);
        for (const auto& k : t->scaleKeys) e = std::max(e, k.frame);
    } else if (auto* m = o->as<scene::MatAnim>()) {
        for (const auto& k : m->colorKeys) e = std::max(e, k.frame);
        for (const auto& k : m->alphaKeys) e = std::max(e, k.frame);
        for (const auto& k : m->transKeys) e = std::max(e, k.frame);
        for (const auto& k : m->texKeys) e = std::max(e, k.frame);
    }
    return e;
}
}  // namespace

// The (objects ...) (visibles ...) (xfms ...) arrays of a configuration
// Object: each a DataArray (u32 type 0x10, u16 count, u32 line) of nodes
// (u32 type: 0 int, 1 float, 5 symbol / 0x12 string: u32 length + bytes)
// [C data: every configuration of trackpanel.milo reads to its end so].
std::vector<VocalTrackView::ConfigEntry> VocalTrackView::readConfig(const scene::Object& o) {
    const Bytes& d = o.record;
    auto be32 = [&](size_t p) { return uint32_t(d[p]) << 24 | uint32_t(d[p + 1]) << 16 | uint32_t(d[p + 2]) << 8 | uint32_t(d[p + 3]); };
    struct Node {
        bool isStr = false;
        float f = 0;
        int i = 0;
        std::string s;
    };
    auto array = [&](const char* tag) {
        std::vector<Node> out;
        const size_t n = std::strlen(tag);
        size_t p = 0;
        for (; p + n + 4 <= d.size(); ++p)
            if (be32(p) == n && std::memcmp(&d[p + 4], tag, n) == 0) break;
        p += 4 + n;
        if (p + 10 > d.size() || be32(p) != 0x10) return out;
        const size_t count = size_t(d[p + 4]) << 8 | d[p + 5];
        p += 10;
        for (size_t k = 0; k < count && p + 8 <= d.size(); ++k) {
            const uint32_t type = be32(p), v = be32(p + 4);
            p += 8;
            Node nd;
            if (type == 1) std::memcpy(&nd.f, &v, 4);
            else if (type == 0) nd.i = int(v), nd.f = float(nd.i);
            else {
                if (p + v > d.size()) break;
                nd.isStr = true, nd.s.assign(reinterpret_cast<const char*>(&d[p]), v), p += v;
            }
            out.push_back(nd);
        }
        return out;
    };
    const auto objs = array("objects"), vis = array("visibles"), xf = array("xfms");
    std::vector<ConfigEntry> v;
    for (size_t k = 0; k < objs.size(); ++k) {
        ConfigEntry e;
        e.object = objs[k].s;
        e.visible = k < vis.size() ? vis[k].i != 0 : true;
        for (size_t j = 0; j < 9 && k * 9 + j < xf.size(); ++j) e.xfm[j] = xf[k * 9 + j].f;
        v.push_back(e);
    }
    return v;
}

// set_local_pos / set_local_rot (Euler degrees) / set_local_scale
// [C data; I: the Euler order x then y then z].
scene::Xfm VocalTrackView::configXfm(const ConfigEntry& e) {
    const float k = 3.14159265f / 180.0f;
    const float cx = std::cos(e.xfm[3] * k), sx = std::sin(e.xfm[3] * k), cy = std::cos(e.xfm[4] * k), sy = std::sin(e.xfm[4] * k),
                cz = std::cos(e.xfm[5] * k), sz = std::sin(e.xfm[5] * k);
    // Rows are the local axes (x, y, z) in the parent's frame.
    const float r[9] = {cy * cz, cy * sz, -sy, sx * sy * cz - cx * sz, sx * sy * sz + cx * cz, sx * cy, cx * sy * cz + sx * sz, cx * sy * sz - sx * cz, cx * cy};
    scene::Xfm x;
    for (int i = 0; i < 3; ++i)
        for (int j = 0; j < 3; ++j) x.rot[size_t(i * 3 + j)] = r[i * 3 + j] * e.xfm[size_t(6 + i)];
    x.pos = {e.xfm[0], e.xfm[1], e.xfm[2]};
    return x;
}

void VocalTrackView::applyConfig(const scene::Directory& dir, const std::string& name) {
    const scene::Object* o = dir.get(name);
    if (!o) return;
    for (const ConfigEntry& e : readConfig(*o)) {
        const scene::Object* t = dir.find(e.object);
        if (!t) continue;
        pose_.setShowing(t, e.visible);
        pose_.setLocal(t, configXfm(e));
    }
}

bool VocalTrackView::load(scene::MiloLibrary& lib) {
    // ui/track_panel.dta's track/trackpanel.milo holds the vocal track: its
    // VocalTrackDir `vocals`, stored inline (a copy of track/vocals.milo)
    // [C data]; drawn through the panel's Cam.cam like the HUD.
    try {
        scene::Milo& panel = lib.load("track/gen/trackpanel.milo_xbox");
        for (const auto& [owner, d] : panel.root().subdirs)
            if (owner == "vocals" && d && d->cls == "VocalTrackDir") vox_ = d.get();
        panelCam_ = panel.root().get("Cam.cam");
        panel_ = &panel;
        try {
            scene::Milo& shared = lib.load("track/gen/track_shared.milo_xbox");
            auto& linked = panel.root().linked;
            if (std::find(linked.begin(), linked.end(), &shared.root()) == linked.end()) linked.push_back(&shared.root());
        } catch (const std::exception& e) {
            SDL_Log("RB vocals: track_shared.milo: %s", e.what());
        }
    } catch (const std::exception& e) {
        SDL_Log("RB vocals: trackpanel.milo: %s (the 2D stand-in)", e.what());
        vox_ = nullptr;
        return false;
    }
    if (!vox_ || !panelCam_ || !panelCam_->as<scene::Cam>()) {
        SDL_Log("RB vocals: trackpanel.milo has no vocals / Cam.cam (the 2D stand-in)");
        vox_ = nullptr;
        return false;
    }
    cam_ = panelCam_->as<scene::Cam>();
    env_ = vox_->get("track.env") ? vox_->get("track.env")->as<scene::Environ>() : nullptr;
    // The VocalTrackDir's own layout: vocals_top_wide (the vocal track at the
    // top, 16:9, scrolling) [C data; I: RB's code picks it (only the
    // tutorial's script names one: vocals_bottom_*)].
    applyConfig(*vox_, "vocals_top_wide");
    // The parts RB's VocalTrackDir draws itself per note / phrase are
    // hidden as templates (their meshes placed by the view) [I].
    for (const char* n : {"phrase_marker.mesh", "beat_marker.mesh", "downbeat_marker.mesh", "beat_marker_preview.mesh", "downbeat_marker_preview.mesh",
                          "vocal_tambourine_gem.mesh", "vocal_tambourine_gem_preview.mesh", "vocal_tambourine_missed.mesh", "vocal_deploy_mask.mesh",
                          "freestyle_mask.mesh", "debug_score.grp", "vocal_h2h_trim.mesh", "vocal_h2h_background.mesh", "remote_Background.mesh",
                          "spotlight_vocals.mesh", "vocal_track_deploy.mesh", "spotlight_feedback.mesh"})
        if (const scene::Object* o = obj(n)) pose_.setShowing(o, false);
    static const bool beatlesLegacy = SDL_getenv("GD09_BEATLESVOX_LEGACY") != nullptr;
    if (!beatlesLegacy && obj("tubes_default")) loadBeatles();
    SDL_Log("RB vocals: trackpanel's vocals (VocalTrackDir, %d objects), env %s", int(vox_->objects.size()), env_ ? "track.env" : "none");
    if (SDL_getenv("GD09_VOCALSCENE_LOG"))
        for (const char* n : {"vocal_warning.mnm", "track_flash_all_on.mnm", "vocal_mask.mnm"})
            if (const scene::MatAnim* m = obj(n) ? obj(n)->as<scene::MatAnim>() : nullptr) {
                SDL_Log("RB vocals: %s mat %s rate %u", n, m->mat.c_str(), m->anim.rate);
                for (const auto& k : m->colorKeys) SDL_Log("  color %.1f: %.2f %.2f %.2f %.2f", double(k.frame), double(k.v[0]), double(k.v[1]), double(k.v[2]), double(k.v[3]));
                for (const auto& k : m->alphaKeys) SDL_Log("  alpha %.1f: %.2f", double(k.frame), double(k.v[0]));
            }
    return true;
}

// The panel's configuration (track_paneldir.dta): N_player_wide with N gem
// tracks; its `vocals` entry places the VocalTrackDir in the panel [C data].
void VocalTrackView::placePanel(const State& s) {
    static const char* force = SDL_getenv("GD09_VOCALS_PANEL");  // development aid: a panel configuration
    // RB's code picks the configuration [I]: the vocals alone take
    // 1_player_wide's place for them (the lane across the top, as with the
    // band; vocal_only_wide's puts it at the bottom, the place of the
    // tutorials' vocals_bottom_* layouts, not the vocals_top_wide used here).
    const std::string want = force && *force ? std::string(force) : std::to_string(std::clamp(s.gemTracks, 1, 3)) + "_player_wide";
    if (want == panelConfig_) return;
    panelConfig_ = want;
    scene::Xfm base;
    if (const scene::Object* o = panel_->root().get(want))
        for (const ConfigEntry& e : readConfig(*o))
            if (e.object == "vocals") base = configXfm(e);
    panelBase_ = base;
    if (SDL_getenv("GD09_VOCALSCENE_LOG"))
        SDL_Log("RB vocals: panel configuration %s: vocals at %.2f %.2f %.2f", want.c_str(), double(base.pos[0]), double(base.pos[1]), double(base.pos[2]));
}

void VocalTrackView::setEnv(gfx::MaterialRenderer& mr) {
    if (frameSet_) return;
    frameSet_ = true;
    gfx::LightEnv le;
    if (env_) le = cache_->lightEnv(*env_, &pose_);
    mr.setFrame(camera_, le, viewW_, viewH_);
}

float VocalTrackView::drawText(gfx::MaterialRenderer& mr, const void* key, const scene::Text& t, const std::string& str, const scene::Xfm& world,
                               const float* tint) {
    const scene::Font* font = t.dir && !t.font.empty() ? t.dir->resolve<scene::Font>(t.font) : nullptr;
    if (!font || str.empty()) return 0;
    setEnv(mr);
    gfx::FontMetrics fm(*font);
    gfx::TextStyle st;
    st.size = t.size, st.leading = t.leading, st.wrapWidth = 0, st.italics = t.italics;
    st.align = t.align, st.capsMode = t.capsMode, st.markup = t.markup, st.color = t.color;
    const gfx::TextLayout layout = gfx::layoutText(&fm, str, st);
    if (!textDrawer_) textDrawer_ = std::make_unique<gfx::TextDrawer>(*cache_);
    // Card C42: Chalet's material is prelit (its colour from the vertices),
    // so a tint multiplying the material's colour never showed: the colour
    // goes in as the text's colour, the tint keeps only the alpha.
    static const bool tintLegacy = SDL_getenv("GD09_LYRICCOL_LEGACY") != nullptr;
    const float alphaOnly[4] = {1, 1, 1, tint ? tint[3] : 1.0f};
    if (tint && !tintLegacy) textDrawer_->draw(mr, key, *font, layout, gfx::toMat4(world), tint, alphaOnly);
    else textDrawer_->draw(mr, key, *font, layout, gfx::toMat4(world), nullptr, tint);
    return layout.maxWidth() * std::sqrt(world.rot[0] * world.rot[0] + world.rot[1] * world.rot[1] + world.rot[2] * world.rot[2]);
}

void VocalTrackView::drawMember(gfx::MaterialRenderer& mr, const scene::Object* o, const scene::Directory* dir, int depth) {
    if (!o || depth > 8 || !pose_.showing(o)) return;
    if (auto* m = o->as<scene::Mesh>()) {
        setEnv(mr);
        gfx::drawMesh(mr, *cache_, *m, gfx::toMat4(pose_.world(m)), &pose_);
    } else if (auto* g = o->as<scene::Group>()) {
        if (!g->dir) return;
        for (const std::string& n : g->objects) {
            const scene::Object* c = g->dir->resolve(n);
            if (c && c != g) drawMember(mr, c, g->dir, depth + 1);
        }
    } else if (auto* t = o->as<scene::Text>()) {
        // The texts are the view's (lyrics, phrase feedback): drawn by
        // drawScene; a nested directory's with a string set here (card C48:
        // player_feedback's solo_percent.txt) at its place.
        if (auto it = texts_.find(o); depth > 0 && it != texts_.end()) drawText(mr, o, *t, it->second, pose_.world(o), nullptr);
    } else if (o->as<scene::BandLabel>()) {
        drawLabel(mr, *o);
    } else if (o->as<scene::DirObj>() && dir) {
        for (const auto& [owner, d] : dir->subdirs)
            if (d && owner == o->name) {
                pose_.setDirBase(d.get(), o);
                if (const scene::Object* dg = d->get("draw_order.grp")) drawMember(mr, dg, d.get(), depth + 1);
                else
                    for (const scene::Object* c : gfx::dirDrawList(*d)) drawMember(mr, c, d.get(), depth + 1);
            }
    }
}

void VocalTrackView::drawScene(Canvas& c, const VocalTrack& track, const VocalPlayer& judge, const State& s) {
    notesDrawn_ = lyricsDrawn_ = 0;
    gfx::Renderer& r = c.renderer();
    int vx, vy, vw, vh;
    r.pictureRect(vx, vy, vw, vh);
    viewW_ = vw, viewH_ = vh;
    frameSet_ = false;
    placePanel(s);
    gfx::MaterialRenderer& mr = r.materials();
    // track_paneldir.dta reset: the panel's Cam.cam at the origin [C data].
    // The VocalTrackDir sits at the configuration's place in the panel
    // (a translation on the disc): the camera moves the other way instead.
    scene::Xfm cx = pose_.world(panelCam_);
    cx.pos = {-panelBase_.pos[0], -panelBase_.pos[1], -panelBase_.pos[2]};
    camera_.world = gfx::toMat4(cx);
    camera_.yFov = cam_->yFov, camera_.nearPlane = cam_->nearPlane, camera_.farPlane = cam_->farPlane;
    camera_.ortho = cam_->yFov == 0;
    camera_.aspect = float(viewW_) / float(viewH_);
    // The layout in the VocalTrackDir's frame: the now bar's x, the pitch
    // range pitch_bottom.trans .. pitch_top.trans [C data].
    auto wpos = [&](const char* n, int k, float fallback) {
        const scene::Object* o = obj(n);
        return o ? pose_.world(o).pos[size_t(k)] : fallback;
    };
    nowX_ = wpos("now_bar.grp", 0, -6.4f);
    pitchLoY_ = wpos("pitch_bottom.trans", 2, 1.0f), pitchHiY_ = wpos("pitch_top.trans", 2, 3.0f);
    tubeZ_ = wpos("now_bar.grp", 1, 0.0f) - 0.02f;  // in front of the background [I]
    rightX_ = wpos("fade_right.mesh", 0, 12.0f), leftX_ = wpos("fade_left.mesh", 0, -12.0f);
    // Card C6: the Beatles' track names its edges and the now bar by Trans
    // [C data: track_left / track_right / now_bar.trans].
    State sp = s;
    if (beatles_) {
        nowX_ = wpos("now_bar.trans", 0, nowX_);
        leftX_ = wpos("track_left.trans", 0, leftX_), rightX_ = wpos("track_right.trans", 0, rightX_);
        tubeZ_ = wpos("now_bar.trans", 1, tubeZ_ + 0.02f) - 0.02f;
        if (sp.partCount <= 0) sp.parts[0] = &track, sp.partCount = 1;
        // num_lyric_lines.anim: frame 1 the lead row, 2 the harmony row too [C data: its keys].
        const float lines = sp.partCount > 1 ? 2.0f : 1.0f;
        if (lines != linesFrame_) linesFrame_ = lines, setFrame(obj("num_lyric_lines.anim"), lines);
        static bool logged = false;
        if (!logged) {
            logged = true;
            auto P = [&](const char* n) {
                if (const scene::Object* o = obj(n)) {
                    const scene::Xfm w = pose_.world(o);
                    SDL_Log("RB vocals: %s at %.2f %.2f %.2f", n, double(w.pos[0]), double(w.pos[1]), double(w.pos[2]));
                }
            };
            for (const char* n : {"now_bar.trans", "track_left.trans", "track_right.trans", "track_top.trans", "track_bottom.trans", "pitch_bottom.trans",
                                  "pitch_top.trans", "scroller.trans", "lead_lyric_scroller.trans", "harmony_lyric_scroller.trans",
                                  "semibold_word_lead_agenda02.txt", "semibold_word_harmony_agenda02.txt", "phrase_marker.mesh"})
                P(n);
        }
    }
    // The scroll: the stretch from the now bar to the right fade in kAheadMs [I].
    unitsPerMs_ = (rightX_ - nowX_) / kAheadMs;
    // The pitch range: the notes in view, at least an octave, two semitones
    // of room each side [I: RB's range follows the phrases' notes].
    {
        int lo = 127, hi = 0;
        for (int k = 0; k < std::max(1, sp.partCount); ++k) {  // C6: every part's notes
            const VocalTrack& tk = sp.partCount > 0 && sp.parts[k] ? *sp.parts[k] : track;
            for (const VocalNote& n : tk.notes) {
                if (n.ms + n.durationMs < s.t - 1000) continue;
                if (n.ms > s.t + kAheadMs + 1000) break;
                if (!n.unpitched) lo = std::min(lo, n.pitch), hi = std::max(hi, n.pitch);
            }
        }
        if (lo > hi) lo = 55, hi = 67;
        float a = float(lo) - 2, b = float(hi) + 2;
        if (b - a < 12) a = 0.5f * (a + b) - 6, b = a + 12;
        // Eased toward the new range so the tubes do not jump [I].
        const float k = rangeHi_ - rangeLo_ <= 0 ? 1.0f : 0.08f;
        rangeLo_ += (a - rangeLo_) * k, rangeHi_ += (b - rangeHi_) * k;
    }
    // The pitch arrow at the singer's pitch (octave-folded to the target) on the now bar.
    if (const scene::Object* pa = obj("pitch_arrow.grp")) {
        const bool show = s.voicePitch >= 0 && s.loudness > 0.01f;
        pose_.setShowing(pa, show);
        if (show) {
            float p = s.voicePitch;
            const float target = judge.targetPitch(s.t);
            if (target >= 0) {
                while (p - target > 6) p -= 12;
                while (target - p > 6) p += 12;
            }
            pitchNow_ = p;
            scene::Xfm l = pose_.local(pa);
            const float want = pitchZ(p), now = pose_.world(pa).pos[2];
            l.pos[2] += want - now;
            pose_.setLocal(pa, l);
        }
    }
    // Card C42: play_intro.trig (intro.tnm on vocals.grp, track_flash_all_on.mnm)
    // at 30 frames a second from the intro [C data: the trigger and anims;
    // I: the rate, k30_fps, gives the original's 0.6 s settle], held at the
    // end. GD09_VOXINTRO_LEGACY=1: not played.
    static const bool introLegacy = SDL_getenv("GD09_VOXINTRO_LEGACY") != nullptr;
    if (!introLegacy && s.introAtMs > -1e29f) {
        const float f = std::max(0.0f, (s.t - s.introAtMs) * 0.03f);
        for (const char* n : {"intro.tnm", "track_flash_all_on.mnm"}) {
            const scene::Object* a = obj(n);
            if (!a) continue;
            const float end = animEnd(a), fr = std::min(f, end);
            pose_.setFrame(a, fr);
        }
        introFrame_ = f;
    }
    // indv_player_warning.trig / _off.trig: vocal_warning.mnm, background.mat
    // white at frame 0, red at 10, white again at 20 [C data: the keys]: in
    // danger it runs to 10 and holds red, out of it from 10 on to 20 [I:
    // the triggers' ranges; the original's strip stays red while the
    // vocalist is in danger, captures b4 from song 39 s], 30 a second.
    if (const scene::Object* w = obj("vocal_warning.mnm"); w && !SDL_getenv("GD09_VOXWARN_LEGACY")) {
        static const bool forceDanger = SDL_getenv("GD09_VOXDANGER") != nullptr;  // development aid: always in danger
        const int want = s.danger || forceDanger ? 1 : 0;
        // The first frame starts at rest (frame 0).
        if (want != warningSeen_) warningAtMs_ = warningSeen_ < 0 && !want ? -1e30f : s.t, warningSeen_ = want;
        const float run = std::max(0.0f, (s.t - warningAtMs_) * 0.03f);
        pose_.setFrame(w, want ? std::min(10.0f, run) : warningAtMs_ < -1e29f ? 0.0f : std::min(20.0f, 10.0f + run));
    }
    for (const scene::Object* o : gfx::dirDrawList(*vox_)) drawMember(mr, o, vox_, 0);
    drawTambourine(mr, track, judge, s);
    if (beatles_) {
        drawMarkers(mr, *sp.parts[0], s);
        drawTubesB(mr, sp);
        drawLyricsB(mr, sp);
    } else {
        drawMarkers(mr, track, s);
        drawTubes(mr, track, s);
        drawFuse(mr, s);
        drawLyrics(mr, track, judge, s);
    }
    // The phrase's rating (phrase_feedback.txt) for a while after it [I: 1.2 s].
    if (const scene::Text* fb = obj("phrase_feedback.txt") ? obj("phrase_feedback.txt")->as<scene::Text>() : nullptr;
        fb && s.lastRating && s.t - s.lastRatingMs < 1200 && s.t >= s.lastRatingMs) {
        // Upright, at its place and size: its configured turn (-36, -180,
        // -180 degrees) faces it away through this view's Euler order [I].
        scene::Xfm at = pose_.world(fb);
        const float sc = std::sqrt(at.rot[0] * at.rot[0] + at.rot[1] * at.rot[1] + at.rot[2] * at.rot[2]);
        at.rot = {sc, 0, 0, 0, sc, 0, 0, 0, sc};
        drawText(mr, fb, *fb, s.lastRating, at, nullptr);
    }
    if (textDrawer_) textDrawer_->collect();
    if (static const bool log = SDL_getenv("GD09_VOCALSCENE_LOG") != nullptr; log) {
        static float next = -1e30f;
        if (s.t >= next) {
            next = s.t + 5000;
            const gfx::Mat4 vp = camera_.viewProj(false);
            auto scr = [&](float x, float z, float& sx, float& sy) {
                const float y = tubeZ_;
                const float cw = vp.at(3, 0) * x + vp.at(3, 1) * y + vp.at(3, 2) * z + vp.at(3, 3);
                sx = 0.5f + 0.5f * (vp.at(0, 0) * x + vp.at(0, 1) * y + vp.at(0, 2) * z + vp.at(0, 3)) / cw;
                sy = 0.5f - 0.5f * (vp.at(1, 0) * x + vp.at(1, 1) * y + vp.at(1, 2) * z + vp.at(1, 3)) / cw;
            };
            float ax, ay, bx, by;
            scr(nowX_, pitchLoY_, ax, ay), scr(rightX_, pitchHiY_, bx, by);
            SDL_Log("RB vocals %.0f: now x %.2f (screen %.3f) .. right %.2f (%.3f); pitch z %.2f..%.2f (screen y %.3f..%.3f); %d tubes, %d words", double(s.t),
                    double(nowX_), double(ax), double(rightX_), double(bx), double(pitchLoY_), double(pitchHiY_), double(ay), double(by), notesDrawn_, lyricsDrawn_);
        }
    }
}

// The phrase markers: phrase_marker.mesh at each phrase's end in view
// [C data: the mesh; I: RB marks the phrase ends].
void VocalTrackView::drawMarkers(gfx::MaterialRenderer& mr, const VocalTrack& track, const State& s) {
    const scene::Mesh* m = obj("phrase_marker.mesh") ? obj("phrase_marker.mesh")->as<scene::Mesh>() : nullptr;
    if (!m) return;
    scene::Xfm w = pose_.world(m);
    setEnv(mr);
    // Card C45: the original's marker stands at the phrase's last note's end
    // (5-8 px after the tube, b4 at wall 45, 49, 60 and song 25), not at
    // the 105 note's end (ours stood up to 107 px later).
    // GD09_MARKER_LEGACY=1: the 105 end.
    static const bool legacy = SDL_getenv("GD09_MARKER_LEGACY") != nullptr;
    for (const VocalPhrase& p : track.phrases) {
        float endMs = p.endMs;
        if (!legacy && p.lastNote >= 0 && size_t(p.lastNote) < track.notes.size()) {
            const VocalNote& n = track.notes[size_t(p.lastNote)];
            endMs = n.ms + n.durationMs;
        }
        const float x = xOf(endMs, s.t);
        if (x < nowX_ - 1.0f || x > rightX_) continue;
        w.pos[0] = x;
        gfx::drawMesh(mr, *cache_, *m, gfx::toMat4(w), &pose_);
    }
}

// The tubes: one quad per note from its start to its end at its pitch
// (talkies across the middle), 3d_tube_pitched.mat / 3d_tube_nonpitched_tube.mat,
// Overdrive phrases 3d_tube_spotlight.mat [C data: the materials; I: the shape].
void VocalTrackView::drawTubes(gfx::MaterialRenderer& mr, const VocalTrack& track, const State& s) {
    const scene::Mesh* tmpl = obj("now_bar.mesh") ? obj("now_bar.mesh")->as<scene::Mesh>() : nullptr;
    if (!tmpl) return;
    auto mat = [&](const char* n) { return obj(n) ? obj(n)->as<scene::Mat>() : nullptr; };
    const scene::Mat* mats[3] = {mat("3d_tube_pitched.mat"), mat("3d_tube_nonpitched_tube.mat"), mat("3d_tube_spotlight.mat")};
    verts_.clear(), indices_.clear();
    std::vector<std::pair<int, int>> ranges[3];  // per material: first index, count
    static const float tubeH = SDL_getenv("GD09_TUBE_H") ? float(std::atof(SDL_getenv("GD09_TUBE_H"))) : 0.1f;
    float half = tubeH * (pitchHiY_ - pitchLoY_) / 1.8f;  // the tube's half height [I] (before C49)
    // Card C49: the tube is the VocalTrackDir's pitched.line, a RndLine whose
    // width (0.4 in the scroller's units, the record's tail: width, fold
    // angle pi/2, two flags) is the tube's full height, its texture's soft
    // edges included [C data; I: the tail's layout]. The original's tubes
    // measure ~11 px at half brightness, 17 px to the glow's edge (b4, song
    // 25); the old 0.1 x range / 1.8 drew 6. GD09_TUBEW_LEGACY=1: the old.
    static const bool widthLegacy = SDL_getenv("GD09_TUBEW_LEGACY") != nullptr;
    if (!widthLegacy && !SDL_getenv("GD09_TUBE_H")) {
        if (tubeWidth_ < 0) {
            tubeWidth_ = 0.4f;
            if (const scene::Object* l = obj("pitched.line"); l && l->record.size() >= 14) {
                const Bytes& d = l->record;
                const size_t p = d.size() - 10;
                const uint32_t v = uint32_t(d[p]) << 24 | uint32_t(d[p + 1]) << 16 | uint32_t(d[p + 2]) << 8 | uint32_t(d[p + 3]);
                float w;
                std::memcpy(&w, &v, 4);
                if (std::isfinite(w) && w > 0.01f && w < 5) tubeWidth_ = w;
            }
            SDL_Log("RB vocals: tube width %.3f (pitched.line)", double(tubeWidth_));
        }
        half = 0.5f * tubeWidth_;
    }
    const float y = tubeZ_;
    auto quad = [&](int kind, float x0, float x1, float z0, float z1, float u0, float u1) {
        if (verts_.size() / 16 + 4 > 65000) return;
        const uint16_t b = uint16_t(verts_.size() / 16);
        const float q[4][4] = {{x0, z0, u0, 1}, {x1, z0, u1, 1}, {x1, z1, u1, 0}, {x0, z1, u0, 0}};
        static const bool swapUv = SDL_getenv("GD09_TUBE_UV") != nullptr;  // development aid
        for (const auto& v : q) verts_.insert(verts_.end(), {v[0], y, v[1], 0, -1, 0, 1, 1, 1, 1, swapUv ? v[3] : v[2], swapUv ? v[2] : v[3], 1, 0, 0, 1});
        const int first = int(indices_.size());
        for (uint16_t k : {0, 1, 2, 0, 2, 3}) indices_.push_back(uint16_t(b + k));
        ranges[kind].push_back({first, 6});
    };
    const float mid = 0.5f * (pitchLoY_ + pitchHiY_);
    for (size_t i = 0; i < track.notes.size(); ++i) {
        const VocalNote& n = track.notes[i];
        if (n.ms + n.durationMs < s.t - 1500) continue;
        if (n.ms > s.t + kAheadMs) break;
        const float x0 = std::max(leftX_, xOf(n.ms, s.t)), x1 = std::min(rightX_, xOf(n.ms + std::max(n.durationMs, 60.0f), s.t));
        if (x1 <= x0) continue;
        const bool od = n.phrase >= 0 && size_t(n.phrase) < track.phrases.size() && track.phrases[size_t(n.phrase)].overdrive;
        int kind = n.unpitched ? 1 : od ? 2 : 0;
        if (!mats[kind]) kind = 0;
        const float z = n.unpitched ? mid : pitchZ(float(n.pitch));
        // The texture's ends are the tube's round caps (its middle column
        // the body): caps a tube-height long at each end [I].
        const float cap = std::min(2 * half, 0.5f * (x1 - x0));
        quad(kind, x0, x0 + cap, z - half, z + half, 0.0f, 0.5f);
        quad(kind, x0 + cap, x1 - cap, z - half, z + half, 0.5f, 0.5f);
        quad(kind, x1 - cap, x1, z - half, z + half, 0.5f, 1.0f);
        // A slide ("+") joins the previous note's end to this one's start [I].
        if (n.text == "+" && i > 0 && !n.unpitched && !track.notes[i - 1].unpitched) {
            const VocalNote& p = track.notes[i - 1];
            const float px = xOf(p.ms + p.durationMs, s.t), pz = pitchZ(float(p.pitch));
            if (px < x0) quad(kind, std::max(leftX_, px), x0, std::min(pz, z) - half, std::max(pz, z) + half, 0.5f, 0.5f);
        }
        ++notesDrawn_;
    }
    if (indices_.empty()) return;
    if (!tubeMesh_) tubeMesh_ = std::make_unique<gfx::DynamicMesh>(cache_->device());
    const gfx::GpuMesh all = tubeMesh_->upload(verts_, indices_);
    setEnv(mr);
    for (int k = 0; k < 3; ++k)
        for (const auto& [first, count] : ranges[k]) {
            if (!mats[k]) continue;
            gfx::GpuMesh part = all;
            part.firstIndex = first, part.indexCount = count;
            gfx::drawMesh(mr, *cache_, *tmpl, gfx::Mat4::identity(), &pose_, mats[k], nullptr, &part);
        }
}

// The lyrics scroll with their notes (RB2's scrolling style): each word at
// its note's x, word.txt's (unpitched_word.txt's for talkies) font, size and
// height [C data]; the phrase being sung white, its sung words lit, the
// others dimmed [I: the colours].
void VocalTrackView::drawLyrics(gfx::MaterialRenderer& mr, const VocalTrack& track, const VocalPlayer& judge, const State& s) {
    const scene::Text* word = obj("word.txt") ? obj("word.txt")->as<scene::Text>() : nullptr;
    const scene::Text* talky = obj("unpitched_word.txt") ? obj("unpitched_word.txt")->as<scene::Text>() : nullptr;
    if (!word) return;
    const int cur = judge.phraseAt(s.t);
    const scene::Xfm ww = pose_.world(word);
    const scene::Xfm tw = talky ? pose_.world(talky) : ww;
    // A word never overlaps the one before it in its phrase: it starts at its
    // note or after that word and a space [I: RB2 spreads crowded words so].
    float pen = -1e9f;
    int penPhrase = -2;
    for (size_t i = 0; i < track.notes.size(); ++i) {
        const VocalNote& n = track.notes[i];
        if (n.ms + n.durationMs < s.t - 1500) continue;
        if (n.ms > s.t + kAheadMs) break;
        if (n.text.empty() || n.text == "+") continue;
        float x = xOf(n.ms, s.t);
        if (n.phrase != penPhrase) pen = -1e9f, penPhrase = n.phrase;
        x = std::max(x, pen);
        if (x > rightX_) continue;
        std::string w = n.text;
        if (!w.empty() && (w.back() == '#' || w.back() == '^')) w.pop_back();  // the talky / slop marks
        if (w.empty()) continue;
        // A word split over notes keeps its hyphen ("walk-" "ing") [captures b4].
        static const bool colLegacy = SDL_getenv("GD09_LYRICCOL_LEGACY") != nullptr;
        if (n.joinNext && !colLegacy) w += "-";
        const bool sung = n.ms <= s.t;
        const bool inCur = n.phrase == cur && cur >= 0;
        static const float kHidden[4] = {0, 0, 0, 0};
        static const float kSung[4] = {0.45f, 0.82f, 1.0f, 1.0f}, kNow[4] = {1, 1, 1, 1}, kLater[4] = {0.7f, 0.7f, 0.72f, 0.9f};
        const float* tint = inCur ? (sung ? kSung : kNow) : sung ? kLater : kNow;
        // Card C42, the original's colours [captures b4, 1280 x 720 pixels]:
        // upcoming white (gold, about 240,190,40, in an Overdrive phrase),
        // the syllable under the now bar green (90,220,60), sung ones grey
        // (110,110,110). GD09_LYRICCOL_LEGACY=1: as before.
        static const float kWhite[4] = {1, 1, 1, 1}, kGold[4] = {0.94f, 0.75f, 0.16f, 1}, kGreen[4] = {0.35f, 0.86f, 0.24f, 1},
                           kGrey[4] = {0.43f, 0.43f, 0.43f, 1};
        if (!colLegacy) {
            const bool od = n.phrase >= 0 && size_t(n.phrase) < track.phrases.size() && track.phrases[size_t(n.phrase)].overdrive;
            // The syllable's span: to its last "+" slide note.
            float endMs = n.ms + n.durationMs;
            for (size_t j = i + 1; j < track.notes.size() && track.notes[j].text == "+"; ++j) endMs = track.notes[j].ms + track.notes[j].durationMs;
            tint = s.t < n.ms ? (od ? kGold : kWhite) : s.t <= endMs ? kGreen : kGrey;
        }
        const bool tk = n.unpitched && talky;
        scene::Xfm at = tk ? tw : ww;
        at.pos[0] = x;
        const float wd = drawText(mr, &n, tk ? *talky : *word, w, at, x < leftX_ ? kHidden : tint);
        pen = x + wd + (n.joinNext ? 0.0f : 0.3f * (tk ? talky : word)->size);
        if (x >= leftX_) ++lyricsDrawn_;
    }
}

// Card C42: the tambourine sections (PART VOCALS percussion, note 96 shown)
// [C data: the notes; vocal_tambourine_gem.mesh / _missed.mesh, beat_marker.mesh,
// tambourine_now_show.trig / _hide.trig's target on the now bar]. Each gem
// scrolls at its time like a note; one that passed the now bar unhit turns
// to the missed mesh, a hit one is gone; the section's target shows on the
// now bar [captures b4: grey 26 px gems with a faint beat line, red when
// missed, the silver puck on the now bar; I: the section as the gems
// within 4 s of each other, shown from 2.6 s before the first to 0.5 s
// after the last]. GD09_TAMB_LEGACY=1: none.
void VocalTrackView::drawTambourine(gfx::MaterialRenderer& mr, const VocalTrack& track, const VocalPlayer& judge, const State& s) {
    if (SDL_getenv("GD09_TAMB_LEGACY") || track.percussion.empty()) return;
    auto mesh = [&](const char* n) { return obj(n) ? obj(n)->as<scene::Mesh>() : nullptr; };
    const scene::Mesh* gem = mesh("vocal_tambourine_gem.mesh");
    const scene::Mesh* beat = mesh("beat_marker.mesh");
    if (!gem) return;
    // The section holding now (its first and last shown gem).
    bool inSection = false;
    {
        float first = -1, last = -1;
        for (const Percussion& p : track.percussion) {
            if (!p.shown) continue;
            if (first < 0 || p.ms - last > 4000) {
                if (first >= 0 && s.t >= first - 2600 && s.t <= last + 500) inSection = true;
                first = p.ms;
            }
            last = p.ms;
        }
        if (first >= 0 && s.t >= first - 2600 && s.t <= last + 500) inSection = true;
    }
    for (const char* n : {"tambourine_now.grp", "tambourine_now.mesh", "tambourine_target.mesh"})
        if (const scene::Object* o = obj(n)) pose_.setShowing(o, inSection);
    if (inSection != (tambSeen_ == 1)) {
        tambSeen_ = inSection ? 1 : 0;
        // tambourine_now_show / _hide: their shows / hides (the target on the now bar).
        if (const scene::Object* t = obj(inSection ? "tambourine_now_show.trig" : "tambourine_now_hide.trig"))
            if (auto* et = t->as<scene::EventTrigger>()) {
                // Card C48: the whole trigger (its streak_meter_flip.anim: the
                // streak meter's disc flips away for the section; it shows
                // tambourine_smasher, the target on the now bar, and hides the
                // pitch arrow; _hide.trig the other way) [C data].
                // GD09_VOXFLIP_LEGACY=1: its shows / hides only.
                if (!SDL_getenv("GD09_VOXFLIP_LEGACY")) {
                    trigger(*et, s.t);
                } else {
                    for (const std::string& n : et->shows)
                        if (const scene::Object* o = obj(n)) pose_.setShowing(o, true);
                    for (const auto& [n, delay] : et->hideDelays)
                        if (const scene::Object* o = obj(n)) pose_.setShowing(o, false);
                }
            }
    }
    // The gems: vocal_tambourine_gem.mesh (no parent: the view places it)
    // in the lane's frame (beat_marker.mesh's, under Background.mesh) at the
    // lane's middle; a missed one with vocal_tambourine_missed.mat (its own
    // mesh is empty: the MultiMesh tambourine_missed.mm draws the gem's
    // quad with it) [C data; I: the lane's middle].
    const scene::Mat* missMat = obj("vocal_tambourine_missed.mat") ? obj("vocal_tambourine_missed.mat")->as<scene::Mat>() : nullptr;
    const scene::Object* frame = beat ? static_cast<const scene::Object*>(beat) : obj("Background.mesh");
    const scene::Xfm fw = frame ? pose_.world(frame) : scene::Xfm{};
    const float mid = 0.5f * (pitchLoY_ + pitchHiY_);
    setEnv(mr);
    for (size_t i = 0; i < track.percussion.size(); ++i) {
        const Percussion& p = track.percussion[i];
        if (!p.shown) continue;
        const float x = xOf(p.ms, s.t);
        if (x < leftX_ || x > rightX_) continue;
        const bool hit = judge.percussionHit(i);
        const bool passed = p.ms < s.t - 120.0f;
        if (beat) {
            scene::Xfm w = fw;
            w.pos[0] = x;
            gfx::drawMesh(mr, *cache_, *beat, gfx::toMat4(w), &pose_);
        }
        if (hit && p.ms <= s.t) continue;
        scene::Xfm w = fw;
        w.pos = {x, tubeZ_ - 0.01f, mid};
        const float sc = std::sqrt(pose_.world(gem).rot[0] * pose_.world(gem).rot[0] + pose_.world(gem).rot[1] * pose_.world(gem).rot[1] + pose_.world(gem).rot[2] * pose_.world(gem).rot[2]);
        const float fs = std::sqrt(fw.rot[0] * fw.rot[0] + fw.rot[1] * fw.rot[1] + fw.rot[2] * fw.rot[2]);
        if (fs > 0)
            for (float& r : w.rot) r *= sc / fs;
        gfx::drawMesh(mr, *cache_, *gem, gfx::toMat4(w), &pose_, passed && !hit && missMat ? missMat : nullptr);
    }

}

// Card C49: the pitch arrow's trail. pitched_effect.grp (in pitch_arrow.grp)
// holds pitch_fuse_flare.part, pitch_fuse_smoke.part and pitch_fuse_smoke01.part
// (pitch_fuse.part, which the anims key too, stands outside it) [C data]; Pitch_fuse.anim keys their emit rates and
// the flare's sizes by the singer's miss (fuseFrame_), pitch_fuse_colors.anim
// their start colours green -> gold (spotlight_start / _stop.trig, an
// Overdrive phrase) [C data: the keys]. They run on the song clock (seconds
// x 30) while the arrow shows. GD09_VOXFUSE_LEGACY=1: no trail.
void VocalTrackView::applyParticleAnim(const scene::Object* anim, float frame) {
    if (!anim || !fuse_) return;
    std::vector<rbprop::KeySet> sets;
    rbprop::parse(anim->record, sets);
    for (const rbprop::KeySet& k : sets) {
        if (k.keys.empty() || !anim->dir) continue;
        const scene::Object* target = anim->dir->resolve(k.target);
        gfx::ParticleSystem* sys = nullptr;
        for (gfx::ParticleSystem& ps : fuse_->systems())
            if (&ps.def() == target) sys = &ps;
        if (!sys) continue;
        std::array<float, 4> v = k.keys.front().v;
        if (frame >= k.keys.back().frame) v = k.keys.back().v;
        else
            for (size_t i = 0; i + 1 < k.keys.size(); ++i) {
                const rbprop::Key &a = k.keys[i], &b = k.keys[i + 1];
                if (a.frame <= frame && frame < b.frame) {
                    const float u = b.frame > a.frame && k.interp != 0 ? (frame - a.frame) / (b.frame - a.frame) : 0.0f;
                    for (size_t j = 0; j < 4; ++j) v[j] = a.v[j] + (b.v[j] - a.v[j]) * u;
                }
            }
        gfx::ParticleSystem::Params& pr = sys->params();
        const int axis = k.sub == "y" ? 1 : 0;
        if (k.prop == "emit_rate") pr.emitRate[size_t(axis)] = v[0];
        else if (k.prop == "start_size") pr.startSize[size_t(axis)] = v[0];
        else if (k.prop == "delta_size") pr.deltaSize[size_t(axis)] = v[0];
        else if (k.prop == "start_color_low") pr.startColorLow = v;
        else if (k.prop == "start_color_high") pr.startColorHigh = v;
        // mid_color_*: the definition's (no running copy of them) [I].
    }
}

void VocalTrackView::drawFuse(gfx::MaterialRenderer& mr, const State& s) {
    static const bool legacy = SDL_getenv("GD09_VOXFUSE_LEGACY") != nullptr;
    const scene::Object* grp = obj("pitched_effect.grp");
    const scene::Object* arrow = obj("pitch_arrow.grp");
    if (legacy || !grp || !arrow || !cache_) return;
    if (!fuse_) {
        fuse_ = std::make_unique<gfx::ParticleSet>(grp, 4999u);
        if (const scene::Object* f = obj("pitch_fuse.part")) fuse_->add(f, 5003u);  // Pitch_fuse.anim's, outside the group
    }
    if (fuse_->empty()) return;
    applyParticleAnim(obj("Pitch_fuse.anim"), fuseFrame_);
    const scene::Object* colors = obj("pitch_fuse_colors.anim");
    auto it = colors ? animFrame_.find(colors) : animFrame_.end();
    applyParticleAnim(colors, it != animFrame_.end() ? it->second : 0.0f);
    fuse_->setEmitting(pose_.showing(arrow) && fuseFrame_ > -1.0f);
    fuse_->update(pose_, scene::Xfm{}, s.t * 0.001f * 30.0f);
    if (static const bool log = SDL_getenv("GD09_VOXLOG") != nullptr; log) {
        static float next = -1e30f;
        if (s.t >= next) {
            next = s.t + 1000;
            for (gfx::ParticleSystem& ps : fuse_->systems())
                SDL_Log("RB vocals %.0f: fuse %s count %d emit %.2f..%.2f frame %.2f world %.2f %.2f %.2f", double(s.t), ps.def().name.c_str(), ps.count(),
                        double(ps.params().emitRate[0]), double(ps.params().emitRate[1]), double(fuseFrame_), double(pose_.world(&ps.def()).pos[0]),
                        double(pose_.world(&ps.def()).pos[1]), double(pose_.world(&ps.def()).pos[2]));
        }
    }
    if (fuse_->count() == 0) return;
    setEnv(mr);
    if (!fusePr_) fusePr_ = std::make_unique<gfx::ParticleRenderer>(cache_->device());
    fuse_->draw(*fusePr_, mr, *cache_, camera_, gfx::Mat4::identity(), &pose_);
}

// ---- Card C6: the Beatles' VocalTrackDir (lead + up to two harmonies) ----

namespace {

// A property of an Object's DataArray record by its key: the node after
// the key symbol (a string / symbol, or a number) [C data: tube_style /
// font_style records, keys as vocals.dta names them].
bool recordProp(const Bytes& d, const char* key, std::string* str, float* num) {
    auto be32 = [&](size_t p) { return uint32_t(d[p]) << 24 | uint32_t(d[p + 1]) << 16 | uint32_t(d[p + 2]) << 8 | uint32_t(d[p + 3]); };
    const size_t n = std::strlen(key);
    for (size_t p = 0; p + n + 12 <= d.size(); ++p) {
        if (be32(p) != n || std::memcmp(&d[p + 4], key, n) != 0) continue;
        size_t q = p + 4 + n;
        const uint32_t type = be32(q), v = be32(q + 4);
        q += 8;
        if (type == 1 || type == 0) {
            if (num) {
                if (type == 1) std::memcpy(num, &v, 4);
                else *num = float(int(v));
            }
            if (str) str->clear();
            return true;
        }
        if (type == 4 || type == 5 || type == 0x12) {  // an object, a symbol, a string
            if (q + v > d.size()) return false;
            if (str) str->assign(reinterpret_cast<const char*>(&d[q]), v);
            return true;
        }
        return false;
    }
    return false;
}

// tube_style's colour symbols (green yellow orange brown purple blue white)
// as RGB [I: the symbol's plain colour; the lyrics' sung syllable takes it].
std::array<float, 4> styleColor(const std::string& sym) {
    if (sym == "green") return {0.30f, 0.85f, 0.30f, 1};
    if (sym == "yellow") return {0.95f, 0.85f, 0.20f, 1};
    if (sym == "orange") return {1.00f, 0.55f, 0.10f, 1};
    if (sym == "brown") return {0.70f, 0.45f, 0.20f, 1};
    if (sym == "purple") return {0.62f, 0.32f, 0.85f, 1};
    if (sym == "blue") return {0.25f, 0.55f, 1.00f, 1};
    return {1, 1, 1, 1};
}

}  // namespace

void VocalTrackView::loadBeatles() {
    beatles_ = true;
    auto mat = [&](const std::string& n) { return n.empty() || !obj(n) ? nullptr : obj(n)->as<scene::Mat>(); };
    if (const scene::Object* ts = obj("tubes_default")) {
        const Bytes& d = ts->record;
        static const char* const keys[3] = {"lead", "harmony_1", "harmony_2"};
        float same = 0;
        recordProp(d, "same_as_harmony_1", nullptr, &same);
        recordProp(d, "test_size", nullptr, &tubeSize_);
        for (int k = 0; k < 3; ++k) {
            const std::string base = keys[k];
            std::string back, front, phon, col;
            const int from = k == 2 && same != 0 ? 1 : k;  // same_as_harmony_1: harmony 2 takes harmony 1's
            recordProp(d, (std::string(keys[from]) + "_back").c_str(), &back, nullptr);
            recordProp(d, (std::string(keys[from]) + "_front").c_str(), &front, nullptr);
            recordProp(d, (base + "_phoneme").c_str(), &phon, nullptr);
            recordProp(d, (std::string(keys[from]) + "_color").c_str(), &col, nullptr);
            tubeStyle_[size_t(k)] = {mat(back), mat(front), mat(phon), styleColor(col)};
            SDL_Log("RB vocals: %s tube back %s front %s phoneme %s colour %s", base.c_str(), back.c_str(), front.c_str(), phon.c_str(), col.c_str());
        }
    }
    auto text = [&](const std::string& n) { return n.empty() || !obj(n) ? nullptr : obj(n)->as<scene::Text>(); };
    if (const scene::Object* fs = obj("font_agenda_semibold")) {
        std::string a, b, c, e;
        recordProp(fs->record, "lead_text", &a, nullptr);
        recordProp(fs->record, "lead_phoneme_text", &b, nullptr);
        recordProp(fs->record, "harmony_text", &c, nullptr);
        recordProp(fs->record, "harmony_phoneme_text", &e, nullptr);
        leadText_ = text(a), leadPhonemeText_ = text(b), harmText_ = text(c), harmPhonemeText_ = text(e);
    }
    // The tube Lines and phoneme groups are the VocalTrackDir's templates
    // (drawn per note by the view) [I].
    for (const char* n : {"phoneme_mask.mesh", "harmony_deploy.mesh", "lead_deploy.mesh", "deploy_mask_lyric.mesh", "freestyle_mask01.mesh",
                          "freestyle_mask_remote.mesh", "freestyle_mask_remote_solo.mesh"})
        if (const scene::Object* o = obj(n)) pose_.setShowing(o, false);
    SDL_Log("RB vocals: Beatles tube style (size %.3f), lead text %s, harmony text %s", double(tubeSize_), leadText_ ? "yes" : "no", harmText_ ? "yes" : "no");
}

// The tubes of every part: one strip per note from its start to its end at
// its pitch (talkies across the middle) with the part's back mat, then its
// front (talkies: the phoneme mat), test_size x 2 high (tube_style apply
// sets the Lines' width so) [C data; I: the strip shape, the caps].
void VocalTrackView::drawTubesB(gfx::MaterialRenderer& mr, const State& s) {
    const scene::Mesh* tmpl = obj("now_bar.mesh") ? obj("now_bar.mesh")->as<scene::Mesh>() : nullptr;
    if (!tmpl) return;
    verts_.clear(), indices_.clear();
    struct Range {
        int layer;
        const scene::Mat* mat;
        int first;
    };
    std::vector<Range> ranges;
    const float y = tubeZ_, half = tubeSize_;
    auto quad = [&](int layer, const scene::Mat* m, float x0, float x1, float z0, float z1, float u0, float u1, float dy) {
        if (!m || verts_.size() / 16 + 4 > 65000) return;
        const uint16_t b = uint16_t(verts_.size() / 16);
        const float q[4][4] = {{x0, z0, u0, 1}, {x1, z0, u1, 1}, {x1, z1, u1, 0}, {x0, z1, u0, 0}};
        for (const auto& v : q) verts_.insert(verts_.end(), {v[0], y + dy, v[1], 0, -1, 0, 1, 1, 1, 1, v[2], v[3], 1, 0, 0, 1});
        ranges.push_back({layer, m, int(indices_.size())});
        for (uint16_t k : {0, 1, 2, 0, 2, 3}) indices_.push_back(uint16_t(b + k));
    };
    const float mid = 0.5f * (pitchLoY_ + pitchHiY_);
    const int n = std::max(1, s.partCount);
    for (int part = n - 1; part >= 0; --part) {  // the lead drawn last, on top
        const VocalTrack* t = s.parts[part];
        if (!t) continue;
        const TubeStyle& st = tubeStyle_[size_t(part)];
        for (size_t i = 0; i < t->notes.size(); ++i) {
            const VocalNote& nt = t->notes[i];
            if (nt.ms + nt.durationMs < s.t - 1500) continue;
            if (nt.ms > s.t + kAheadMs) break;
            const float x0 = std::max(leftX_, xOf(nt.ms, s.t)), x1 = std::min(rightX_, xOf(nt.ms + std::max(nt.durationMs, 60.0f), s.t));
            if (x1 <= x0) continue;
            const float z = nt.unpitched ? mid : pitchZ(float(nt.pitch));
            const scene::Mat* front = nt.unpitched && st.phoneme ? st.phoneme : st.front;
            const float cap = std::min(2 * half, 0.5f * (x1 - x0));
            // Layers: 0 the backs, 1 the fronts, a part's above the one after it.
            const float dy = -0.001f * float(n - part);
            for (int layer = 0; layer < 2; ++layer) {
                const scene::Mat* m = layer == 0 ? (nt.unpitched ? nullptr : st.back) : front;
                const int L = layer * 3 + (2 - part);
                quad(L, m, x0, x0 + cap, z - half, z + half, 0.0f, 0.5f, dy);
                quad(L, m, x0 + cap, x1 - cap, z - half, z + half, 0.5f, 0.5f, dy);
                quad(L, m, x1 - cap, x1, z - half, z + half, 0.5f, 1.0f, dy);
                // A slide ("+") joins the previous note's end to this one's start.
                if (nt.slide && i > 0 && !nt.unpitched && !t->notes[i - 1].unpitched) {
                    const VocalNote& p = t->notes[i - 1];
                    const float px = xOf(p.ms + p.durationMs, s.t), pz = pitchZ(float(p.pitch));
                    if (px < x0) quad(L, m, std::max(leftX_, px), x0, std::min(pz, z) - half, std::max(pz, z) + half, 0.5f, 0.5f, dy);
                }
            }
            ++notesDrawn_;
        }
    }
    if (indices_.empty()) return;
    std::stable_sort(ranges.begin(), ranges.end(), [](const Range& a, const Range& b) { return a.layer < b.layer; });
    if (!tubeMesh_) tubeMesh_ = std::make_unique<gfx::DynamicMesh>(cache_->device());
    const gfx::GpuMesh all = tubeMesh_->upload(verts_, indices_);
    setEnv(mr);
    for (const Range& r : ranges) {
        gfx::GpuMesh part = all;
        part.firstIndex = r.first, part.indexCount = 6;
        gfx::drawMesh(mr, *cache_, *tmpl, gfx::Mat4::identity(), &pose_, r.mat, nullptr, &part);
    }
}

// One lyric row: the syllables of its parts at their notes' x (a word never
// overlapping the one before it), the row's Text (the phoneme Text for
// talkies) at its place [C data: the Texts, lyrics.grp / lyrics_harmony.grp].
// Colours [I]: upcoming the Text's own colour (gold in an Overdrive phrase),
// the syllable being sung its part's tube colour, sung ones grey.
void VocalTrackView::drawLyricRow(gfx::MaterialRenderer& mr, const State& s, const std::vector<std::pair<const VocalTrack*, int>>& src,
                                  const scene::Text* word, const scene::Text* talky) {
    if (!word) return;
    struct Syl {
        const VocalNote* n;
        const VocalTrack* t;
        size_t idx;
        int part;
    };
    std::vector<Syl> syl;
    for (const auto& [t, part] : src) {
        if (!t) continue;
        for (size_t i = 0; i < t->notes.size(); ++i) {
            const VocalNote& n = t->notes[i];
            if (n.ms + n.durationMs < s.t - 1500) continue;
            if (n.ms > s.t + kAheadMs) break;
            if (n.text.empty() || n.slide) continue;
            // Harmony 2's syllable sung with harmony 1's on the same tick is
            // the same word: one shown [I].
            bool dup = false;
            for (const Syl& o : syl) dup = dup || (o.part != part && o.n->tick == n.tick);
            if (!dup) syl.push_back({&n, t, i, part});
        }
    }
    std::stable_sort(syl.begin(), syl.end(), [](const Syl& a, const Syl& b) { return a.n->tick < b.n->tick; });
    const scene::Xfm ww = pose_.world(word);
    const scene::Xfm tw = talky ? pose_.world(talky) : ww;
    if (static int logged = 0; logged < 2)
        ++logged, SDL_Log("RB vocals: lyric row text align 0x%x colour %.2f %.2f %.2f %.2f size %.2f", word->align, double(word->color[0]), double(word->color[1]),
                          double(word->color[2]), double(word->color[3]), double(word->size));
    // Upcoming syllables white [I: the Texts' authored colour is the
    // editor's preview].
    const std::array<float, 4> own = {1, 1, 1, 1};
    static const float kGold[4] = {0.94f, 0.75f, 0.16f, 1}, kGrey[4] = {0.43f, 0.43f, 0.43f, 1};
    float pen = -1e9f;
    for (const Syl& y : syl) {
        const VocalNote& n = *y.n;
        const float x = std::max(xOf(n.ms, s.t), pen);
        if (x > rightX_) continue;
        std::string w = n.text;
        while (!w.empty() && w.back() == '/') w.pop_back();  // a charting mark, not shown [I]
        if (w.empty()) continue;
        if (n.joinNext) w += "-";
        float endMs = n.ms + n.durationMs;
        for (size_t j = y.idx + 1; j < y.t->notes.size() && y.t->notes[j].slide; ++j) endMs = y.t->notes[j].ms + y.t->notes[j].durationMs;
        const bool od = n.phrase >= 0 && size_t(n.phrase) < y.t->phrases.size() && y.t->phrases[size_t(n.phrase)].overdrive;
        const float* tint = s.t < n.ms ? (od ? kGold : own.data()) : s.t <= endMs ? tubeStyle_[size_t(y.part)].color.data() : kGrey;
        const bool tk = n.unpitched && talky;
        scene::Xfm at = tk ? tw : ww;
        at.pos[0] = x;
        if (x < leftX_) {  // scrolled off the track's left edge
            pen = x;
            continue;
        }
        const float wd = drawText(mr, &n, tk ? *talky : *word, w, at, tint);
        pen = x + wd + (n.joinNext ? 0.0f : 0.3f * (tk ? talky : word)->size);
        if (x >= leftX_) ++lyricsDrawn_;
    }
}

// The lead row (lyrics.grp) holds the lead's syllables, the harmony row
// (lyrics_harmony.grp) harmony 1's and 2's [C data: the two rows and their
// Texts; num_lyric_lines.anim shows the harmony row at frame 2].
void VocalTrackView::drawLyricsB(gfx::MaterialRenderer& mr, const State& s) {
    drawLyricRow(mr, s, {{s.parts[0], 0}}, leadText_, leadPhonemeText_);
    if (s.partCount > 1) {
        std::vector<std::pair<const VocalTrack*, int>> h;
        for (int k = 1; k < s.partCount; ++k) h.push_back({s.parts[k], k});
        drawLyricRow(mr, s, h, harmText_ ? harmText_ : leadText_, harmPhonemeText_);
    }
}
