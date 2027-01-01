// SPDX-License-Identifier: LicenseRef-GDE-PolyForm-NC-1.0.0-plus-terms
// Guitar Dream Engine, https://github.com/mbracali/prj-gd-engine. See LICENSE and LICENSE-ADDITIONAL-TERMS.md.
#include "scene/world_objects.h"

#include <SDL3/SDL_log.h>
#include <SDL3/SDL_stdinc.h>

#include <cmath>
#include <cstdlib>
#include <cstring>
#include <functional>
#include <map>
#include <stdexcept>

namespace scene {

namespace {

// Little-endian reads at a position of one record.
class Rd {
public:
    Rd(const Bytes& b, size_t& pos) : b_(b), p_(pos) {}
    uint32_t u32() {
        need(4);
        uint32_t v = miloU32(&b_[p_]);
        p_ += 4;
        return v;
    }
    int32_t i32() { return int32_t(u32()); }
    float f() {
        uint32_t u = u32();
        float v;
        std::memcpy(&v, &u, 4);
        return v;
    }
    bool b() {
        need(1);
        return b_[p_++] != 0;
    }
    std::string str() {
        uint32_t n = u32();
        need(n);
        std::string s(reinterpret_cast<const char*>(b_.data() + p_), n);
        p_ += n;
        return s;
    }
    template <size_t N> void fs(std::array<float, N>& a) {
        for (float& v : a) v = f();
    }
    void xfm(Xfm& x) {
        fs(x.rot);
        fs(x.pos);
    }
    // A count followed by that many items of at least `minBytes` each.
    uint32_t count(size_t minBytes) {
        uint32_t n = u32();
        if (minBytes && n > (b_.size() - p_) / minBytes) throw std::runtime_error("implausible list size");
        return n;
    }
    std::vector<std::string> strs() {
        std::vector<std::string> v(count(4));
        for (auto& s : v) s = str();
        return v;
    }
    template <size_t N> std::vector<Key<N>> keys() {
        std::vector<Key<N>> v(count((N + 1) * 4));
        for (auto& k : v) {
            fs(k.v);
            k.frame = f();
        }
        return v;
    }
    ObjectHeader header() { return readObjectHeaderAt(b_, p_); }
    void trans(Trans& t) { readTransAt(b_, p_, t); }
    void draw(Draw& d) { readDrawAt(b_, p_, d); }
    // RndAnimatable v4 (@ 0x821e96c0).
    void anim(Animatable& a) {
        if (u32() != 4) throw std::runtime_error("Anim version (decoder reads 4)");
        a.unknown = u32();
        a.rate = u32();
    }
    Bitmap bitmap() {
        ByteReader r(b_);
        r.seek(p_);
        Bitmap bm = readBitmap(r);
        p_ = r.pos();
        return bm;
    }

private:
    void need(size_t n) const {
        if (n > b_.size() || p_ > b_.size() - n) throw std::runtime_error("record ends early");
    }
    const Bytes& b_;
    size_t& p_;
};

[[noreturn]] void bad(const std::string& what) { throw std::runtime_error(what); }

void checkVersion(uint32_t v, const char* cls, uint32_t want) {
    if (v != want) bad(std::string(cls) + " version " + std::to_string(v) + " (decoder reads " + std::to_string(want) + ")");
}

CamTarget camTarget(Rd& r) {
    CamTarget t;
    t.rev = r.u32();
    if (t.rev >= 0x1c && t.rev != 36 && t.rev != 38 && t.rev != 42) bad("CamShot target revision " + std::to_string(t.rev));  // RB: 36 (RB 0x8228EBA8)
    t.object = r.str();
    t.subpart = r.str();
    return t;
}

// RB: BandCamShot::Load RB 0x822D9640 (rev 14): CamShot::Load RB 0x82296E20
// (rev 36; keyframe RB 0x822947A0, target ref RB 0x8228EBA8), then the
// band targets (RB 0x822D6E90), next_shot and zero_time [C: every
// instance decodes exactly, agents' whole-disc check; names from the
// property tables, a few I].
// Rock Band 2's BandCamShot rev 18 [C data: all 4645 disc records (the
// venues, the store, practice space, loading screens) read to their end]:
// CamShot rev 38 with RB's rev-36 keyframes (targets rev 38); after the
// category an i32 [Q], crowd_3d, unused, hide / show lists, crowd,
// crowd_rotate, glow_spot, draw / post-proc overrides, ps3_per_pixel, a u32
// [Q]; the band targets with one more u8 each [Q; read last]; next_shot,
// zero_time, (frame, trigger) pairs, two triggers and two u32 [Q] (no
// selection_weight / platform_only pair as in rev 14: the i32 after the
// category is kept as platform_only [I]).
void readBandCamShot18(Rd& r, BandCamShot& c) {
    checkVersion(r.u32(), "CamShot", 38);
    c.header = r.header();
    r.anim(c.anim);
    c.keyframes.resize(r.count(100));
    for (auto& k : c.keyframes) {
        k.duration = r.f();
        k.blend = r.f();
        k.blendEase = r.f();
        k.fieldOfView = r.f();
        r.xfm(k.xfm);
        r.fs(k.screenOffset);
        k.blurDepth = r.f();
        k.maxBlur = r.f();
        k.minBlur = r.f();
        k.focusBlurMultiplier = r.f();
        k.targets.resize(r.count(12));
        for (auto& t : k.targets) t = camTarget(r);
        k.focalTarget = camTarget(r);
        k.parent = camTarget(r);
        k.useParentRotation = r.b();
        k.shakeNoiseAmp = r.f();
        k.shakeNoiseFreq = r.f();
        r.fs(k.shakeMaxAngle);
        k.zoomFov = r.f();
    }
    c.looping = r.b();
    c.loopKeyframe = r.i32();
    c.pathEase = r.f();
    c.nearPlane = r.f();
    c.farPlane = r.f();
    c.useDepthOfField = r.b();
    c.filter = r.f();
    c.clampHeight = r.f();
    c.path = r.str();
    c.fadeTime = r.f();
    c.category = r.str();
    c.selectionWeight = 1;  // [I]: rev 18 stores none
    c.platformOnly = r.i32();
    c.crowd3d.resize(r.count(8));
    for (auto& p : c.crowd3d) p.first = r.u32(), p.second = r.u32();
    c.unused = r.u32();
    c.hideList = r.strs();
    c.showList = r.strs();
    c.crowd = r.str();
    c.crowdRotate = r.i32();
    c.glowSpot = r.str();
    c.drawOverrides = r.strs();
    c.postProcOverrides = r.strs();
    c.ps3PerPixel = r.b();
    // BandCamShot's flags (band_macros.dta kValidMale 1 .. kBCSBDistNull 4,
    // Near 8, Far 16, Closeup 32, Behind 64, kValid* attitudes 256..2048,
    // kBCSBFacingNull 4096, Left 8192, Right 16384) [C data: video_01's
    // coop_v_c 0x4f23 = closeup, facing right, all genders and attitudes;
    // coop_v_n 0x2f0b near / left; coop_v_c06 0x1f43 behind / null].
    c.bcsFlags = r.u32();
    c.bandTargets.resize(r.count(41));
    for (auto& t : c.bandTargets) {
        t.target = r.str();
        t.teleport = r.b();
        r.xfm(t.to);
        t.anim = r.str();
        t.returns = r.b();
        t.freeze = r.b();
        t.freezeDelay = r.f();
        t.fastForward = r.f();
        t.forwardEvent = r.str();
        t.selfShadow = r.b();
        t.spotCutout = r.b();
        t.floorShadow = r.b();
        t.targetIk = r.str();
        t.worldIk = r.str();
        t.worldProp = r.str();
        t.targetProp = r.str();
        t.envOverride = r.str();
        r.b();  // [Q]
    }
    c.nextShot = r.str();
    c.zeroTime = r.f();
    c.triggers.resize(r.count(8));
    for (auto& [frame, trig] : c.triggers) frame = r.f(), trig = r.str();
    c.trigger1 = r.str();
    c.trigger2 = r.str();
    r.u32();  // [Q] (0, 30 .. 300)
    r.u32();  // [Q]
}

// gd09 spec 4.2: BandCamShot rev 27 [C: 6227/6227]: CamShot 42, the band
// targets, zero_time, (frame, trigger) pairs, event_at_start / _end,
// min_time, max_time, next_shots, crowd_audio_volume, reset_event_at_start.
void readCamShot42(Rd& r, CamShot& c);
void readBandCamShot27(Rd& r, BandCamShot& c) {
    CamShot& base = c;
    base.version = r.u32();
    checkVersion(base.version, "CamShot", 42);
    readCamShot42(r, base);
    base.version = 27;
    c.bandTargets.resize(r.count(41));
    for (auto& t : c.bandTargets) {
        t.target = r.str();
        t.teleport = r.b();
        r.xfm(t.to);
        t.anim = r.str();
        t.returns = r.b();
        t.freeze = r.b();
        t.freezeDelay = r.f();
        t.fastForward = r.f();
        t.forwardEvent = r.str();
        t.selfShadow = r.b();
        t.spotCutout = r.b();
        t.floorShadow = r.b();
        t.targetIk = r.str();
        t.worldIk = r.str();
        t.worldProp = r.str();
        t.targetProp = r.str();
        t.envOverride = r.str();
        r.b();      // teleport_hold
        r.u32();    // force_lod
        r.str();    // focus_interest
        r.str();    // focus_dir
        for (int i = 0; i < 5; ++i) r.f();  // focus start, duration, headweight, blend in / out
    }
    c.zeroTime = r.f();
    c.triggers.resize(r.count(8));
    for (auto& [frame, trig] : c.triggers) frame = r.f(), trig = r.str();
    c.trigger1 = r.str();  // event_at_start
    c.trigger2 = r.str();  // event_at_end
    c.minTime = r.u32();
    c.maxTime = r.u32();
    c.nextShots = r.strs();
    if (!c.nextShots.empty()) c.nextShot = c.nextShots.front();
    c.crowdAudioVolume = r.f();
    c.resetEventAtStart = r.b();
}

void readBandCamShot(Rd& r, BandCamShot& c) {
    if (c.version == 27) return readBandCamShot27(r, c);
    if (c.version == 18) return readBandCamShot18(r, c);
    checkVersion(c.version, "BandCamShot", 14);
    checkVersion(r.u32(), "CamShot", 36);
    c.header = r.header();
    r.anim(c.anim);
    c.keyframes.resize(r.count(100));
    for (auto& k : c.keyframes) {
        k.duration = r.f();
        k.blend = r.f();
        k.blendEase = r.f();
        k.fieldOfView = r.f();
        r.xfm(k.xfm);
        r.fs(k.screenOffset);
        k.blurDepth = r.f();
        k.maxBlur = r.f();
        k.minBlur = r.f();
        k.focusBlurMultiplier = r.f();
        k.targets.resize(r.count(12));
        for (auto& t : k.targets) t = camTarget(r);
        k.focalTarget = camTarget(r);
        k.parent = camTarget(r);
        k.useParentRotation = r.b();
        k.shakeNoiseAmp = r.f();
        k.shakeNoiseFreq = r.f();
        r.fs(k.shakeMaxAngle);
        k.zoomFov = r.f();
    }
    c.looping = r.b();
    c.loopKeyframe = r.i32();
    c.pathEase = r.f();
    c.nearPlane = r.f();
    c.farPlane = r.f();
    c.useDepthOfField = r.b();
    c.filter = r.f();
    c.clampHeight = r.f();
    c.path = r.str();
    c.fadeTime = r.f();
    c.category = r.str();
    c.selectionWeight = r.f();
    c.platformOnly = r.i32();
    c.crowd3d.resize(r.count(8));
    for (auto& p : c.crowd3d) p.first = r.u32(), p.second = r.u32();
    c.unused = r.u32();
    c.hideList = r.strs();
    c.showList = r.strs();
    c.crowd = r.str();
    c.crowdRotate = r.i32();
    c.glowSpot = r.str();
    c.drawOverrides = r.strs();
    c.postProcOverrides = r.strs();
    c.ps3PerPixel = r.b();
    c.bandTargets.resize(r.count(40));
    for (auto& t : c.bandTargets) {
        t.target = r.str();
        t.teleport = r.b();
        r.xfm(t.to);
        t.anim = r.str();
        t.returns = r.b();
        t.freeze = r.b();
        t.freezeDelay = r.f();
        t.fastForward = r.f();
        t.forwardEvent = r.str();
        t.selfShadow = r.b();
        t.spotCutout = r.b();
        t.floorShadow = r.b();
        t.targetIk = r.str();
        t.worldIk = r.str();
        t.worldProp = r.str();
        t.targetProp = r.str();
        t.envOverride = r.str();
    }
    c.nextShot = r.str();
    c.zeroTime = r.f();
}

// CamShot::Load @ 0x8222de20; keyframe @ 0x8222a5b8 (the field offsets in
// comments are the keyframe's in memory).
// Rock Band 2's CamShot rev 38 (ui/main/gen/main.milo_xbox's camshot_*.shot)
// [C data: every main-menu shot ends exactly so]: RB's rev-36 keyframes
// (targets rev 38) and fields up to platform_only, then an i32 (-1 in every
// record, unknown [Q]), crowd_3d .. glow_spot as rev 36, then a u8 and a u32
// in place of draw_overrides, post_proc_overrides and ps3_per_pixel [Q].
void readCamShot38(Rd& r, CamShot& c) {
    c.header = r.header();
    r.anim(c.anim);
    c.keyframes.resize(r.count(100));
    for (auto& k : c.keyframes) {
        k.duration = r.f();
        k.blend = r.f();
        k.blendEase = r.f();
        k.fieldOfView = r.f();
        r.xfm(k.xfm);
        r.fs(k.screenOffset);
        k.blurDepth = r.f();
        k.maxBlur = r.f();
        k.minBlur = r.f();
        k.focusBlurMultiplier = r.f();
        k.targets.resize(r.count(12));
        for (auto& t : k.targets) t = camTarget(r);
        k.focalTarget = camTarget(r);
        k.parent = camTarget(r);
        k.useParentRotation = r.b();
        k.shakeNoiseAmp = r.f();
        k.shakeNoiseFreq = r.f();
        r.fs(k.shakeMaxAngle);
        k.zoomFov = r.f();
    }
    c.looping = r.b();
    c.loopKeyframe = r.i32();
    c.pathEase = r.f();
    c.nearPlane = r.f();
    c.farPlane = r.f();
    c.useDepthOfField = r.b();
    c.filter = r.f();
    c.clampHeight = r.f();
    c.path = r.str();
    c.fadeTime = r.f();
    c.category = r.str();
    c.selectionWeight = r.f();
    c.platformOnly = r.i32();
    r.i32();  // [Q]
    c.crowd3d.resize(r.count(8));
    for (auto& p : c.crowd3d) p.first = r.u32(), p.second = r.u32();
    c.unused = r.u32();
    c.hideList = r.strs();
    c.showList = r.strs();
    c.crowd = r.str();
    c.crowdRotate = r.i32();
    c.glowSpot = r.str();
    r.b();    // [Q]
    r.u32();  // [Q]
}

// The Beatles: Rock Band's CamShot rev 42 (card C2) [C data: all 19 disc
// records (ui/background, ui/loading, credits, story_hint) end exactly so]:
// rev 38's keyframes, each with one more u8 after zoom_fov [Q]; then
// looping, loop_keyframe, near, far, use_depth_of_field, filter,
// clamp_height, path, fade_time, category, selection_weight, platform_only
// (no path_ease and no rev-38 i32 between them [I: by the data's shape]),
// crowd_3d, unused, hide_list, show_list, a u8 (1 on the disc) and a u32
// [Q], a name (background.milo: "match_to_songEASE.anim", the PropAnim that
// eases the shot's path_frame [I]) and a u32 [Q].
void readCamShot42Fitted(Rd& r, CamShot& c) {
    c.header = r.header();
    r.anim(c.anim);
    c.keyframes.resize(r.count(100));
    for (auto& k : c.keyframes) {
        k.duration = r.f();
        k.blend = r.f();
        k.blendEase = r.f();
        k.fieldOfView = r.f();
        r.xfm(k.xfm);
        r.fs(k.screenOffset);
        k.blurDepth = r.f();
        k.maxBlur = r.f();
        k.minBlur = r.f();
        k.focusBlurMultiplier = r.f();
        k.targets.resize(r.count(12));
        for (auto& t : k.targets) t = camTarget(r);
        k.focalTarget = camTarget(r);
        k.parent = camTarget(r);
        k.useParentRotation = r.b();
        k.shakeNoiseAmp = r.f();
        k.shakeNoiseFreq = r.f();
        r.fs(k.shakeMaxAngle);
        k.zoomFov = r.f();
        r.b();  // [Q]
    }
    c.looping = r.b();
    c.loopKeyframe = r.i32();
    c.pathEase = 0;
    c.nearPlane = r.f();
    c.farPlane = r.f();
    c.useDepthOfField = r.b();
    c.filter = r.f();
    c.clampHeight = r.f();
    c.path = r.str();
    c.fadeTime = r.f();
    c.category = r.str();
    c.selectionWeight = r.f();
    c.platformOnly = r.i32();
    c.crowd3d.resize(r.count(8));
    for (auto& p : c.crowd3d) p.first = r.u32(), p.second = r.u32();
    c.unused = r.u32();
    c.hideList = r.strs();
    c.showList = r.strs();
    r.b();    // [Q]
    r.u32();  // [Q]
    c.easeAnim = r.str();
    r.u32();  // [Q]
}

// gd09 spec 4.1 (CamShot rev 42 in the game's save order) [C: 19/19
// standalone, 6227/6227 inside BandCamShot]: keys as rev 38's plus a u8;
// looping, loop_keyframe, near, far, use_dof, filter, clamp_height, path,
// fade_time, category, platform_only, hide / show lists, glow_spot, draw and
// post-proc overrides, ps3_per_pixel, flags, sync_anim, crowds.
// GD09_CAMSHOT42_LEGACY=1: the earlier reader fitted to the data's shape.
void readCamShot42(Rd& r, CamShot& c) {
    static const bool legacy = SDL_getenv("GD09_CAMSHOT42_LEGACY") != nullptr;
    if (legacy) return readCamShot42Fitted(r, c);
    c.header = r.header();
    r.anim(c.anim);
    c.keyframes.resize(r.count(100));
    for (auto& k : c.keyframes) {
        k.duration = r.f();
        k.blend = r.f();
        k.blendEase = r.f();
        k.fieldOfView = r.f();
        r.xfm(k.xfm);
        r.fs(k.screenOffset);
        k.blurDepth = r.f();
        k.maxBlur = r.f();
        k.minBlur = r.f();
        k.focusBlurMultiplier = r.f();
        k.targets.resize(r.count(12));
        for (auto& t : k.targets) t = camTarget(r);
        k.focalTarget = camTarget(r);
        k.parent = camTarget(r);
        k.useParentRotation = r.b();
        r.fs(k.shakeMaxAngle);  // shake[2]
        k.shakeNoiseAmp = k.shakeMaxAngle[0];
        k.shakeNoiseFreq = k.shakeMaxAngle[1];
        r.fs(k.shakeMaxAngle);  // shake_max_angle[2]
        k.zoomFov = r.f();
        r.b();  // [Q]
    }
    c.looping = r.b();
    c.loopKeyframe = r.i32();
    c.pathEase = 0;
    c.nearPlane = r.f();
    c.farPlane = r.f();
    c.useDepthOfField = r.b();
    c.filter = r.f();
    c.clampHeight = r.f();
    c.path = r.str();
    c.fadeTime = r.f();
    c.category = r.str();
    c.selectionWeight = 1;
    c.platformOnly = r.i32();
    c.hideList = r.strs();
    c.showList = r.strs();
    c.glowSpot = r.str();
    c.drawOverrides = r.strs();
    c.postProcOverrides = r.strs();
    c.ps3PerPixel = r.b();
    c.p9Flags = r.u32();
    c.hasP9Flags = true;
    c.easeAnim = r.str();  // sync_anim
    c.p9Crowds.resize(r.count(16));
    for (auto& cr : c.p9Crowds) {
        cr.crowd = r.str();
        cr.a = r.u32();
        cr.entries.resize(r.count(8));
        for (auto& e : cr.entries) e.first = r.u32(), e.second = r.u32();
        cr.b = r.u32();
    }
    if (!c.p9Crowds.empty()) c.crowd = c.p9Crowds.front().crowd;
}

void readCamShot(Rd& r, CamShot& c) {
    if (c.version == 38) return readCamShot38(r, c);
    if (c.version == 42) return readCamShot42(r, c);
    checkVersion(c.version, "CamShot", 27);
    c.header = r.header();
    r.anim(c.anim);
    c.keyframes.resize(r.count(100));
    for (auto& k : c.keyframes) {
        k.duration = r.f();
        k.blend = r.f();
        k.blendEase = r.f();
        k.fieldOfView = r.f();
        r.xfm(k.xfm);              // +0x18
        r.fs(k.screenOffset);      // +0x58
        k.blurDepth = r.f();       // +0x70
        k.maxBlur = r.f();         // +0x74 (rev >= 24)
        k.focusBlurMultiplier = r.f();  // +0x78 (rev >= 21)
        k.targets.resize(r.count(12));  // +0x7c
        for (auto& t : k.targets) t = camTarget(r);
        k.focalTarget = camTarget(r);   // +0xec (rev >= 27)
        k.parent = camTarget(r);        // +0x9c
        k.useParentRotation = r.b();    // +0xfc
        k.shakeNoiseAmp = r.f();        // +0x64
        k.shakeNoiseFreq = r.f();       // +0x60
        r.fs(k.shakeMaxAngle);          // +0x68
        k.zoomFov = r.f();              // +0x14 (rev >= 22)
    }
    c.looping = r.b();
    c.pathEase = r.f();
    c.nearPlane = r.f();
    c.farPlane = r.f();
    c.useDepthOfField = r.b();
    c.filter = r.f();
    c.clampHeight = r.f();
    c.path = r.str();
    c.fadeTime = r.f();
    c.category = r.str();
    c.selectionWeight = r.f();
    c.crowd3d.resize(r.count(8));  // @ 0x8222a5b8
    for (auto& p : c.crowd3d) p.first = r.u32(), p.second = r.u32();
    c.unused = r.u32();
    c.hideList = r.strs();         // @ 0x82227ad8
    c.crowd = r.str();             // @ 0x82225e68
    c.glowSpot = r.str();          // @ 0x82225ef0
}

void readLightPreset(Rd& r, LightPreset& p) {
    // LightPreset::Load RB 0x822C78E8 (rev 13), keyframe RB 0x822C4D98 [C]:
    // spot entries add a flare name, keyframes add spotlight-drawer entries
    // (3 f32) and nine f32; the preset adds platform_only and the drawers.
    checkVersion(p.version, "LightPreset", 13);
    p.header = r.header();
    r.anim(p.anim);
    p.keyframes.resize(r.count(16));
    for (auto& k : p.keyframes) {
        k.duration = r.f();
        k.fadeOut = r.f();
        k.spots.resize(r.count(45));
        for (auto& s : k.spots) {
            s.intensity = r.f();
            r.fs(s.rotation);
            r.fs(s.color);
            s.target = r.str();
            s.subpart = r.str();  // RB: the flare name
            s.flare = r.b();
        }
        k.environs.resize(r.count(41));
        for (auto& e : k.environs) {
            r.fs(e.ambient);
            e.fogEnable = r.b();
            e.fogStart = r.f();
            e.fogEnd = r.f();
            r.fs(e.fogColor);
        }
        k.lights.resize(r.count(60));
        for (auto& l : k.lights) {
            r.fs(l.rotation);
            r.fs(l.position);
            r.fs(l.color);
            l.range = r.f();
            l.falloff = r.f();
        }
        k.description = r.str();
        k.drawers.resize(r.count(12));
        for (auto& d : k.drawers) d[0] = r.f(), d[1] = r.f(), d[2] = r.f();
        for (float& v : k.extra) v = r.f();
    }
    p.spotlights = r.strs();
    p.environs = r.strs();
    p.lights = r.strs();
    p.looping = r.b();
    p.category = r.str();
    p.adjectives = r.strs();
    p.trigger = r.str();
    p.fadeIn = r.f();
    p.minExcitement = r.i32();
    p.maxExcitement = r.i32();
    p.manual = r.b();
    p.locked = r.b();
    p.platformOnly = r.i32();
    p.spotlightDrawers = r.strs();
}

void readSpotlight(Rd& r, Spotlight& s) {
    // Spotlight::Load RB 0x822B3360 (rev 31), beam RB 0x822AF4A0 [C]: the
    // beam gains a shape before the cutouts; spot_target, light_can_sort,
    // slaves and the colour owner are new.
    // RB2's rev 32 (C59) [C data: all 647 Spotlight records of the disc's
    // world milos and practice_space.milo read to their exact end so]:
    // rev 31's fields with 8 more bytes after the beam's cutouts, zero on
    // every record (two u32 read and dropped; their meaning I). Before C59
    // no RB2 spotlight decoded: no venue or panel beams, cans or flares.
    // GD09_SPOT_REV32_LEGACY=1: rev 32 left undecoded, as before.
    static const bool rev32Legacy = std::getenv("GD09_SPOT_REV32_LEGACY") != nullptr;
    if (s.version != 32 || rev32Legacy) checkVersion(s.version, "Spotlight", 31);
    s.header = r.header();
    r.draw(s.draw);
    r.trans(s.trans);
    s.spotScale = r.f();
    s.spotHeight = r.f();
    auto& b = s.beam;
    b.isCone = r.b();
    b.length = r.f();
    b.bottomRadius = r.f();
    b.topRadius = r.f();
    b.topSideBorder = r.f();
    b.bottomSideBorder = r.f();
    b.bottomBorder = r.f();
    b.material = r.str();
    b.offset = r.f();
    r.fs(b.angleOffset);
    b.brighten = r.f();
    b.xsection = r.str();
    b.expand = r.f();
    b.shape = r.i32();
    b.cutouts = r.strs();
    if (s.version >= 32) r.u32(), r.u32();
    s.lightCan = r.str();
    s.target = r.str();
    s.spotTarget = r.str();
    s.lightCanOffset = r.f();
    s.lightCanSort = r.b();
    r.fs(s.color);
    s.intensity = r.f();
    s.spotMaterial = r.str();
    s.dampingConstant = r.f();
    s.targetSubpart = r.str();
    s.flareMaterial = r.str();
    r.fs(s.flareSize);
    r.fs(s.flareRange);
    s.flareSteps = r.u32();
    s.flareOffset = r.f();
    s.flareEnabled = r.b();
    s.flareVisibilityTest = r.b();
    s.lensSize = r.f();
    s.lensOffset = r.f();
    s.lensMaterial = r.str();
    s.additionalObjects = r.strs();
    s.slaves = r.strs();
    s.targetShadow = r.b();
    s.animateFromPreset = r.b();
    s.animatePositionFromPreset = r.b();
    s.colorOwner = r.str();
}

// gd09 spec 4.9: WorldCrowd rev 10 [C: 71/71]: a u8 per character entry,
// a second environ name, 4 f32 after each placement transform.
void readWorldCrowd10(Rd& r, WorldCrowd& c) {
    r.draw(c.draw);
    c.placementMesh = r.str();
    c.num = r.u32();
    c.characters.resize(r.count(17));
    for (auto& ch : c.characters) {
        ch.character = r.str();
        ch.height = r.f();
        ch.density = r.f();
        ch.radius = r.f();
        r.b();  // [Q]
    }
    c.environName = r.str();
    c.environ3d = r.str();
    c.placementExtra.resize(c.characters.size());
    for (size_t i = 0; i < c.characters.size(); ++i) {
        auto& ch = c.characters[i];
        const uint32_t n = r.count(64);
        ch.placements.resize(n);
        c.placementExtra[i].resize(n);
        for (uint32_t k = 0; k < n; ++k) {
            r.xfm(ch.placements[k]);
            r.fs(c.placementExtra[i][k]);
        }
    }
    c.lod = r.i32();
    c.show3dOnly = r.b();
    c.header = r.header();
}

void readP9WaypointConfiguration(Rd& r, P9WaypointConfiguration& w) {
    checkVersion(w.version, "P9WaypointConfiguration", 11);
    w.header = r.header();
    w.configuration = r.u32();
    const uint32_t nConfigs = r.u32();
    if (nConfigs > 64) bad("implausible configuration count");
    w.entries.resize(r.count(4 + nConfigs * 49));
    for (auto& e : w.entries) {
        e.object = r.str();
        e.slots.resize(nConfigs);
        for (auto& [x, on] : e.slots) {
            r.xfm(x);
            on = r.b();
        }
    }
    w.triggers.resize(nConfigs);
    for (auto& t : w.triggers) t = r.str();
}

void readWorldCrowd(Rd& r, WorldCrowd& c) {
    if (c.version == 10) return readWorldCrowd10(r, c);
    // WorldCrowd::Load RB 0x822B91E0 (rev 8) [C order per the record].
    checkVersion(c.version, "WorldCrowd", 8);
    r.draw(c.draw);
    c.placementMesh = r.str();
    c.num = r.u32();
    c.characters.resize(r.count(16));
    for (auto& ch : c.characters) {  // RB 0x822B5160
        ch.character = r.str();
        ch.height = r.f();
        ch.density = r.f();
        ch.radius = r.f();
    }
    c.environName = r.str();  // RB: no rotate bool; an environ name before the placements
    for (auto& ch : c.characters) {
        ch.placements.resize(r.count(48));
        for (auto& x : ch.placements) r.xfm(x);
    }
    c.lod = r.i32();
    c.show3dOnly = r.b();
    c.header = r.header();  // the object block comes last in this class
}

void readEventTrigger(Rd& r, EventTrigger& e) {
    // EventTrigger::Load RB 0x822123D8 (rev 11) [C]: an anim's period comes
    // before its type, and proxy calls carry an event.
    // RB2's rev 12 (card C6) [C data: 1016 of the disc's top-level
    // EventTriggers without header properties read to their exact end so]:
    // rev 11's fields, then a u32 (0 on every record; I: not identified).
    if (e.version != 12) checkVersion(e.version, "EventTrigger", 11);
    e.header = r.header();
    e.triggerEvents = r.strs();
    e.anims.resize(r.count(30));
    for (auto& a : e.anims) {
        a.anim = r.str();
        a.blend = r.f();
        a.wait = r.b();
        a.delay = r.f();
        a.enable = r.b();
        a.rate = r.u32();
        a.start = r.f();
        a.end = r.f();
        a.period = r.f();
        a.type = r.str();
        a.scale = r.f();
    }
    e.sounds = r.strs();
    e.shows = r.strs();
    e.hideDelays.resize(r.count(8));
    for (auto& h : e.hideDelays) h.first = r.str(), h.second = r.f();
    e.enableEvents = r.strs();
    e.disableEvents = r.strs();
    e.waitForEvents = r.strs();
    e.nextRandom = r.str();
    e.proxyCalls.resize(r.count(8));
    for (auto& p : e.proxyCalls) {
        p.first = r.str(), p.second = r.str();
        e.proxyEvents.push_back(r.str());  // RB: the event symbol
    }
    if (e.version == 12) r.u32();
}

void readEventAnim(Rd& r, EventAnim& e) {
    checkVersion(e.version, "EventAnim", 0);
    e.header = r.header();
    r.anim(e.anim);
    e.keys.resize(r.count(8));
    for (auto& k : e.keys) {
        k.frame = r.f();
        k.events.resize(r.count(8));
        for (auto& [proxy, trig] : k.events) proxy = r.str(), trig = r.str();
    }
}

// RndPostProc::Load RB 0x821913A0 -> RB 0x82190F08 (rev 18) [C]: bloom
// colour, threshold, size, intensity, the luminance map, the shared
// ColorXfm block (RB 0x8221A410), flicker, noise, trails, the frame rate,
// posterize, mirror, distortion (field names from SyncProperty 0x8218FC00).
//
// Rock Band 2's rev 20 (all 165 disc records; the records end exactly)
// [C]: the rev 18 fields up to mirror, then distortion_scale,
// hall_of_time_rate, hall_of_time_color (rgba), hall_of_time_mix and the
// byte hall_of_time_solid (docs/spec/gd09_postproc_fx.md section 1).
// The Beatles: Rock Band's PostProc rev 30 (card C2) [C data: the disc's
// PostProc records read to their end marker; meanings from RB2's rev 20
// where the fields line up, and from background.milo's pp.anim, which keys
// 02testC.pp's bloom_intensity 0.31 / bloom_threshold 8.0 / contrast 28 on
// the record's values]: bloom colour (rgba), bloom intensity, bloom
// threshold, a float [Q: 0 on most], the luminance map, the ColorXfm's 3x4
// (no ColorXfm revision before it), hue, saturation, lightness, contrast,
// brightness, the levels, flicker, noise, trail, emulate fps, posterize,
// mirror and distortion scale as rev 20; then 58 bytes, the gradient map's
// name, 4 floats, the refraction map's name and 56 bytes. Of the 58: f, f
// [I: kaleidoscope complexity, size], u8, f [Q], hall of time rate, colour
// (rgba), mix and solid (u8) [I: the h_o_t_film_*.pp looks set them], f +
// rgb + f [Q]; the 4 floats [I: gradient map opacity, index, start, end].
// The rest is kept unread (p.rev30Tail) [Q].
void readPostProc30Fitted(Rd& r, PostProc& p) {
    p.header = r.header();
    r.fs(p.bloomColor);
    p.bloomIntensity = r.f();
    p.bloomThreshold = r.f();
    p.bloomSize = 0;
    r.f();  // [Q]
    p.luminanceMap = r.str();
    for (float& v : p.colorXfm) v = r.f();
    p.hue = r.f();
    p.saturation = r.f();
    p.lightness = r.f();
    p.contrast = r.f();
    p.brightness = r.f();
    for (auto& lvl : p.levels) r.fs(lvl);
    r.fs(p.flickerIntensity);
    r.fs(p.flickerSecs);
    r.fs(p.noiseBaseScale);
    p.noiseTopScale = r.f();
    p.noiseIntensity = r.f();
    p.noiseStationary = r.b();
    p.noiseMap = r.str();
    p.trailThreshold = r.f();
    p.trailDuration = r.f();
    p.emulateFps = r.f();
    p.posterLevels = r.f();
    p.posterMin = r.f();
    p.mirror = r.f();
    p.distortionScale = r.f();
    r.f(), r.f();  // [I: kaleidoscope complexity, size]
    r.b();         // [Q]
    r.f();         // [Q]
    p.hallRate = r.f();
    r.fs(p.hallColor);
    p.hallMix = r.f();
    p.hallSolid = r.b();
    for (int i = 0; i < 5; ++i) r.f();  // [Q]
    p.gradientMap = r.str();
    for (float& v : p.gradient) v = r.f();
    p.refractionMap = r.str();
    for (float& v : p.rev30Tail) v = r.f();
    // As rev 20: the 3x3 stored per input channel, read per output channel.
    for (int a = 0; a < 3; ++a)
        for (int b = a + 1; b < 3; ++b) std::swap(p.colorXfm[size_t(a * 3 + b)], p.colorXfm[size_t(b * 3 + a)]);
    static bool logged = false;
    if (!logged && SDL_getenv("GD09_UILOG")) {
        logged = true;
        SDL_Log("PostProc rev 30: kaleidoscope, gradient map, refraction and the last 56 bytes are read but not applied (unknown meanings)");
    }
}

// gd09 spec 4.3: PostProc rev 30 in the game's save order [C: 318/318].
// GD09_PP30_LEGACY=1: the earlier fitted reader (mirror / unnamed floats).
void readPostProc30(Rd& r, PostProc& p) {
    p.header = r.header();
    r.fs(p.bloomColor);
    p.bloomIntensity = r.f();
    p.bloomThreshold = r.f();
    p.bloomSize = 0;
    p.luminanceMap = r.str();
    checkVersion(r.u32(), "ColorXfm", 0);
    for (float& v : p.colorXfm) v = r.f();
    p.hue = r.f();
    p.saturation = r.f();
    p.lightness = r.f();
    p.contrast = r.f();
    p.brightness = r.f();
    for (auto& lvl : p.levels) r.fs(lvl);
    r.fs(p.flickerIntensity);
    r.fs(p.flickerSecs);
    r.fs(p.noiseBaseScale);
    p.noiseTopScale = r.f();
    p.noiseIntensity = r.f();
    p.noiseStationary = r.b();
    p.noiseMap = r.str();
    p.trailThreshold = r.f();
    p.trailDuration = r.f();
    p.emulateFps = r.f();
    p.posterLevels = r.f();
    p.posterMin = r.f();
    p.mirror = 0;  // Beatles has no mirror field
    p.kaleidoComplexity = r.f();
    p.kaleidoSize = r.f();
    p.kaleidoAngle = r.f();
    p.kaleidoRadius = r.f();
    p.kaleidoFlipUVs = r.b();
    p.distortionScale = r.f();
    p.hallRate = r.f();
    r.fs(p.hallColor);
    p.hallMix = r.f();
    p.hallSolid = r.b();
    p.motionBlurBlend = r.f();
    r.fs(p.motionBlurWeight);
    p.gradientMap = r.str();
    p.gradientOpacity = r.f();
    p.gradientIndex = r.f();
    p.gradientStart = r.f();
    p.gradientEnd = r.f();
    p.gradient = {p.gradientOpacity, p.gradientIndex, p.gradientStart, p.gradientEnd};
    p.refractionMap = r.str();
    p.refractDist = r.f();
    r.fs(p.refractScale);
    r.fs(p.refractPanning);
    p.refractAngle = r.f();
    r.fs(p.refractVelocity);
    p.chromaticAberration = r.f();
    r.fs(p.vignetteColor);
    p.vignetteIntensity = r.f();
    // As rev 20: the 3x3 stored per input channel, read per output channel.
    for (int a = 0; a < 3; ++a)
        for (int b = a + 1; b < 3; ++b) std::swap(p.colorXfm[size_t(a * 3 + b)], p.colorXfm[size_t(b * 3 + a)]);
}

void readPostProc(Rd& r, PostProc& p) {
    static const bool pp30Legacy = SDL_getenv("GD09_PP30_LEGACY") != nullptr;
    if (p.version == 30) return pp30Legacy ? readPostProc30Fitted(r, p) : readPostProc30(r, p);
    if (p.version != 20) checkVersion(p.version, "PostProc", 18);
    p.header = r.header();
    r.fs(p.bloomColor);
    p.bloomSize = r.f();       // +0x40
    p.bloomIntensity = r.f();  // +0x44
    p.bloomThreshold = r.f();  // +0x3c
    p.luminanceMap = r.str();
    checkVersion(r.u32(), "ColorXfm", 0);
    for (float& v : p.colorXfm) v = r.f();  // the 3x4 transform
    p.hue = r.f();
    p.saturation = r.f();
    p.lightness = r.f();
    p.contrast = r.f();
    p.brightness = r.f();
    for (auto& lvl : p.levels) r.fs(lvl);  // in_lo, in_hi, out_lo, out_hi
    r.fs(p.flickerIntensity);
    r.fs(p.flickerSecs);
    r.fs(p.noiseBaseScale);
    p.noiseTopScale = r.f();
    p.noiseIntensity = r.f();
    p.noiseStationary = r.b();
    p.noiseMap = r.str();
    p.trailThreshold = r.f();
    p.trailDuration = r.f();
    p.emulateFps = r.f();
    p.posterLevels = r.f();
    p.posterMin = r.f();
    p.mirror = r.f();
    if (p.version >= 20) {
        for (float& v : p.rev20Tail) v = r.f();
        p.rev20Flag = r.b();
        // distortion_scale, hall_of_time_rate, _color rgba, _mix, _solid [C].
        p.distortionScale = p.rev20Tail[0];
        p.hallRate = p.rev20Tail[1];
        for (size_t i = 0; i < 4; ++i) p.hallColor[i] = p.rev20Tail[2 + i];
        p.hallMix = p.rev20Tail[6];
        p.hallSolid = p.rev20Flag;
        // Rev 20's 3x3 is stored per input channel (row vectors: out = in x M
        // + bias, as Milo's Transform); the post pass reads it per output
        // channel, so it is transposed here [C data: video_02's fail_snow.pp,
        // three equal rows (1.394 1.654 1.607) with biases (-1.037 -1.231
        // -1.195): the original's failing static is cyan-grey (s17.33 mean
        // 146 174 177), read per output channel it came out pink (197 148 157)].
        for (int a = 0; a < 3; ++a)
            for (int b = a + 1; b < 3; ++b) std::swap(p.colorXfm[size_t(a * 3 + b)], p.colorXfm[size_t(b * 3 + a)]);
        return;
    }
    p.distortionScale = r.f();
}

// The ColorXfm rebuild (docs/spec/gd09_postproc_fx.md section 3) [C]: the
// steps as affine maps v' = A v + t on column vectors (per output channel),
// composed in order. The stored matrices on the disc match it
// (musicvideo1_standard: saturation -100, contrast 80 -> every entry 1.616,
// offset -1.924; contrast 25 -> 1.3299 / -0.1649).
}  // namespace

void buildColorXfm(float hue, float saturation, float lightness, float contrast, float brightness, const std::array<float, 4>& inLo,
                   const std::array<float, 4>& inHi, const std::array<float, 4>& outLo, const std::array<float, 4>& outHi, std::array<float, 9>& outA,
                   std::array<float, 3>& outT) {
    using M3 = std::array<float, 9>;
    M3 A{1, 0, 0, 0, 1, 0, 0, 0, 1};
    std::array<float, 3> t{0, 0, 0};
    auto apply = [&](const M3& S, const std::array<float, 3>& ts) {
        M3 n{};
        std::array<float, 3> nt{};
        for (int r = 0; r < 3; ++r) {
            for (int c = 0; c < 3; ++c)
                for (int k = 0; k < 3; ++k) n[size_t(r * 3 + c)] += S[size_t(r * 3 + k)] * A[size_t(k * 3 + c)];
            nt[size_t(r)] = ts[size_t(r)];
            for (int k = 0; k < 3; ++k) nt[size_t(r)] += S[size_t(r * 3 + k)] * t[size_t(k)];
        }
        A = n, t = nt;
    };
    auto diag = [&](float g, float o) { apply(M3{g, 0, 0, 0, g, 0, 0, 0, g}, {o, o, o}); };
    // 1. Hue (degrees): cyclic channel mixing, built in 120-degree segments
    // with the cosine / sine of (h / 120 x 90 degrees). gd09 C22 (r14 3)
    // [C: with it every stored PostProc (254) and Environ (524) matrix on
    // the disc rebuilds from its parameters]: the step is the transpose of
    // R(a) x P^n (P rows (0,0,1), (1,0,0), (0,1,0); R rows (c,0,s), (s,c,0),
    // (0,s,c)); R = c I + s P commutes with P, so the transpose is the same
    // product of the transposed factors. GD09_HUEXFM_LEGACY=1: R x P^n
    // untransposed (191 of 254 PostProcs).
    static const bool hueLegacy = SDL_getenv("GD09_HUEXFM_LEGACY") != nullptr;
    if (hue != 0) {
        float h = std::fmod(hue, 360.0f);
        if (h < 0) h += 360.0f;
        while (h >= 120.0f) {
            if (hueLegacy) apply(M3{0, 0, 1, 1, 0, 0, 0, 1, 0}, {0, 0, 0});  // r <- b, g <- r, b <- g
            else apply(M3{0, 1, 0, 0, 0, 1, 1, 0, 0}, {0, 0, 0});            // P transposed
            h -= 120.0f;
        }
        const float a = h / 120.0f * 1.57079633f, c = std::cos(a), s = std::sin(a);
        if (hueLegacy) apply(M3{c, 0, s, s, c, 0, 0, s, c}, {0, 0, 0});
        else apply(M3{c, s, 0, 0, c, s, s, 0, c}, {0, 0, 0});
    }
    // 2. Saturation.
    if (saturation != 0) {
        const float s = saturation / 100.0f, k = s <= 0 ? 1 + 2.0f / 3.0f * s : 1 + s, o = (1 - k) / 2;
        apply(M3{k, o, o, o, k, o, o, o, k}, {0, 0, 0});
    }
    // 3. Lightness.
    if (lightness != 0) {
        const float l = lightness / 100.0f;
        if (l < 0) diag(1 + l, 0);
        else diag(1 - l, l);
    }
    // 4. Contrast.
    if (contrast != 0) {
        const float c = contrast / 100.0f, g = c <= 0 ? 1 + 0.99213f * c : 1 / (1 - 0.9921875f * c);
        diag(g, (1 - g) / 2);
    }
    // 5. Brightness.
    if (brightness != 0) diag(1, brightness / 200.0f);
    // 6. Levels, per channel, last.
    {
        M3 S{};
        std::array<float, 3> ts{};
        for (size_t c = 0; c < 3; ++c) {
            const float in = inHi[c] - inLo[c];
            const float g = in != 0 ? (outHi[c] - outLo[c]) / in : 0.0f;
            S[c * 3 + c] = g;
            ts[c] = outLo[c] - inLo[c] * g;
        }
        apply(S, ts);
    }
    outA = A, outT = t;
}

void rebuildColorXfm(PostProc& p) {
    std::array<float, 9> A;
    std::array<float, 3> t;
    buildColorXfm(p.hue, p.saturation, p.lightness, p.contrast, p.brightness, p.levels[0], p.levels[1], p.levels[2], p.levels[3], A, t);
    for (size_t i = 0; i < 9; ++i) p.colorXfm[i] = A[i];
    for (size_t i = 0; i < 3; ++i) p.colorXfm[9 + i] = t[i];
    p.xfmRebuilt = true;
}

namespace {

void readFlare(Rd& r, Flare& f) {
    checkVersion(f.version, "Flare", 4);
    f.header = r.header();
    r.trans(f.trans);
    r.draw(f.draw);
    f.mat = r.str();
    r.fs(f.size);
    r.fs(f.range);
    f.steps = r.u32();
}

void readLightAnim(Rd& r, LightAnim& a) {
    checkVersion(a.version, "LightAnim", 2);
    a.header = r.header();
    r.anim(a.anim);
    a.light = r.str();
    a.colorKeys = r.keys<4>();
    a.keysOwner = r.str();
}

void readEnvAnim(Rd& r, EnvAnim& a) {
    checkVersion(a.version, "EnvAnim", 4);
    a.header = r.header();
    r.anim(a.anim);
    a.environName = r.str();
    a.ambientKeys = r.keys<4>();
    a.keysOwner = r.str();
    a.fogColorKeys = r.keys<4>();   // rev > 1
    a.fogRangeKeys = r.keys<2>();   // rev > 2
}

void readCamAnim(Rd& r, CamAnim& a) {
    checkVersion(a.version, "CamAnim", 2);
    a.header = r.header();
    r.anim(a.anim);
    a.cam = r.str();
    // Q: (fov, frame) pairs; none on the disc.
    a.fovKeys = r.keys<1>();
    a.keysOwner = r.str();
}

void readSet(Rd& r, SetObj& s) {
    checkVersion(s.version, "Set", 0);
    s.header = r.header();
    s.objects = r.strs();
}

void readCubeTex(Rd& r, CubeTex& c) {
    checkVersion(c.version, "CubeTex", 1);
    c.header = r.header();
    c.faceSize = r.u32();
    c.bpp = r.u32();
    for (auto& f : c.files) f = r.str();
    c.inlineBitmaps = r.b();  // PostLoad
    if (c.inlineBitmaps)
        for (auto& b : c.faces) b = r.bitmap();
}

void readWaypoint(Rd& r, Waypoint& w) {
    checkVersion(w.version, "Waypoint", 3);
    w.header = r.header();
    r.draw(w.draw);
    r.trans(w.trans);
    w.flags = r.u32();
    w.connections = r.strs();
    w.radius = r.f();
    r.fs(w.unknown);
}

struct WorldDecoder {
    std::function<std::unique_ptr<Object>()> make;
    std::function<void(Rd&, Object&)> read;
};

template <class T> WorldDecoder dec(void (*fn)(Rd&, T&)) {
    return {[] { return std::unique_ptr<Object>(new T); }, [fn](Rd& r, Object& o) { fn(r, static_cast<T&>(o)); }};
}

const std::map<std::string, WorldDecoder>& worldDecoders() {
    static const std::map<std::string, WorldDecoder> m = {
        {"CamShot", dec<CamShot>(readCamShot)},
        {"BandCamShot", dec<BandCamShot>(readBandCamShot)},
        {"LightPreset", dec<LightPreset>(readLightPreset)},
        {"Spotlight", dec<Spotlight>(readSpotlight)},
        {"WorldCrowd", dec<WorldCrowd>(readWorldCrowd)},
        {"P9WaypointConfiguration", dec<P9WaypointConfiguration>(readP9WaypointConfiguration)},
        {"EventTrigger", dec<EventTrigger>(readEventTrigger)},
        {"EventAnim", dec<EventAnim>(readEventAnim)},
        {"PostProc", dec<PostProc>(readPostProc)},
        {"Flare", dec<Flare>(readFlare)},
        {"LightAnim", dec<LightAnim>(readLightAnim)},
        {"EnvAnim", dec<EnvAnim>(readEnvAnim)},
        {"CamAnim", dec<CamAnim>(readCamAnim)},
        {"Set", dec<SetObj>(readSet)},
        {"CubeTex", dec<CubeTex>(readCubeTex)},
        {"Waypoint", dec<Waypoint>(readWaypoint)},
    };
    return m;
}

std::string nodeText(const DataNode& n) {
    switch (n.type) {
    case 0: return std::to_string(int32_t(n.raw));
    case 1: {
        char b[32];
        std::snprintf(b, sizeof b, "%g", double(n.asFloat()));
        return b;
    }
    case 0x10: case 0x11: case 0x13: {
        std::string s;
        for (const auto& c : n.children) s += (s.empty() ? "" : " ") + nodeText(c);
        return s;
    }
    default: return n.str;
    }
}

}  // namespace

float CamShot::lengthFrames() const {
    float f = 0;
    for (const auto& k : keyframes) f += k.duration + k.blend;
    return f;
}

std::string CamShot::flag(const std::string& key) const {
    // RB2's BandCamShot keeps distance, facing and the valid_* choices in
    // its flags, which worldbase.dta pick_new_shot filters on (flags_any
    // dist / facing); the music-video venues' shots have no such
    // properties at all (GAP-031: video_01 never cut) [C data].
    if (bcsFlags) {
        const uint32_t f = bcsFlags;
        if (key == "distance") return f & 64 ? "behind" : f & 32 ? "closeup" : f & 16 ? "far" : f & 8 ? "near" : "null";
        if (key == "facing") return f & 8192 ? "left" : f & 16384 ? "right" : "null";
        static const std::pair<const char*, uint32_t> kValid[] = {{"valid_male", 1}, {"valid_female", 2}, {"valid_rocker", 256},
                                                                  {"valid_dramatic", 512}, {"valid_banger", 1024}, {"valid_spazz", 2048}};
        for (const auto& [k, bit] : kValid)
            if (key == k) return f & bit ? "1" : "0";
    }
    const auto& c = header.props.children;
    for (size_t i = 0; i + 1 < c.size(); i += 2)
        if (c[i].str == key) return nodeText(c[i + 1]);
    return {};
}

bool isWorldClass(const std::string& cls) { return worldDecoders().count(cls) != 0; }

std::unique_ptr<Object> makeWorldObject(const std::string& cls) {
    auto it = worldDecoders().find(cls);
    return it != worldDecoders().end() ? it->second.make() : std::make_unique<Object>();
}

void readWorldObject(Object& o, const Bytes& record, size_t& pos) {
    auto it = worldDecoders().find(o.cls);
    if (it == worldDecoders().end()) bad("no world decoder for " + o.cls);
    Rd r(record, pos);
    it->second.read(r, o);
}

}  // namespace scene
