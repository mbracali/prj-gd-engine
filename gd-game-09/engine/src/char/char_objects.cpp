// SPDX-License-Identifier: LicenseRef-GDE-PolyForm-NC-1.0.0-plus-terms
// Guitar Dream Engine, https://github.com/mbracali/prj-gd-engine. See LICENSE and LICENSE-ADDITIONAL-TERMS.md.
#include "char/char_objects.h"

#include <SDL3/SDL.h>

#include <cmath>
#include <algorithm>
#include <cmath>
#include <cstring>
#include <functional>
#include <map>
#include <stdexcept>

namespace scene {

namespace {

[[noreturn]] void bad(const std::string& what) { throw std::runtime_error(what); }

// Little-endian reads at a position of one record.
class Rd {
public:
    Rd(const Bytes& b, size_t& pos) : b_(b), p_(pos) {}
    uint32_t u32() {
        need(4);
        const uint8_t* q = b_.data() + p_;
        p_ += 4;
        return miloU32(q);
    }
    uint16_t u16() {
        need(2);
        const uint8_t* q = b_.data() + p_;
        p_ += 2;
        return miloU16(q);
    }
    int16_t s16() { return int16_t(u16()); }
    int32_t i32() { return int32_t(u32()); }
    uint8_t u8() {
        need(1);
        return b_[p_++];
    }
    bool b() { return u8() != 0; }
    float f() {
        uint32_t u = u32();
        float v;
        std::memcpy(&v, &u, 4);
        return v;
    }
    template <size_t N> void fs(std::array<float, N>& a) {
        for (float& v : a) v = f();
    }
    std::string str() {
        uint32_t n = u32();
        if (n > b_.size() - p_) bad("string past the end");
        std::string s(reinterpret_cast<const char*>(b_.data() + p_), n);
        p_ += n;
        return s;
    }
    uint32_t count(size_t minBytes) {
        uint32_t n = u32();
        if (n > (b_.size() - p_) / minBytes) bad("implausible list size");
        return n;
    }
    std::vector<std::string> strs() {
        std::vector<std::string> v(count(4));
        for (auto& s : v) s = str();
        return v;
    }
    uint32_t version(std::initializer_list<uint32_t> ok, const char* what) {
        uint32_t v = u32();
        for (uint32_t x : ok)
            if (v == x) return v;
        bad(std::string(what) + " version " + std::to_string(v));
    }
    ObjectHeader header() { return readObjectHeaderAt(b_, p_); }
    DataNode array() { return readDataArrayAt(b_, p_); }
    void trans(Trans& t) { readTransAt(b_, p_, t); }
    void draw(Draw& d) { readDrawAt(b_, p_, d); }
    void xfm(Xfm& x) {
        fs(x.rot);
        fs(x.pos);
    }
    size_t pos() const { return p_; }
    size_t left() const { return b_.size() - p_; }

private:
    void need(size_t n) {
        if (n > b_.size() - p_) bad("unexpected end of data");
    }
    const Bytes& b_;
    size_t& p_;
};

// CharWeightable::Load 0x8216A190.
CharWeightable weightable(Rd& r) {
    CharWeightable w;
    w.revision = r.version({1, 2, 3}, "CharWeightable");
    w.weight = r.f();
    if (w.revision > 1) w.weightOwner = r.str();
    return w;
}

// ObjectDir PreLoad 0x82322598 (v17) / PostLoad 0x8231ff08; RndDir v9
// (PreLoad 0x821ba438, PostLoad 0x821ba4c8): mirrors scene/objects.cpp.
// RB: ObjectDir PreLoad RB 0x8247FB78 (rev 19) [C]: the viewports are four
// vec3 each (GH2's extra u32 per viewport is gone), then the current
// viewport, the proxy file and the subdirs; no inline-proxy u32.
void objectDirPre(Rd& r, ObjectDirData& o) {
    // Rock Band 2: rev 20, a u8 after the current viewport (as scene/objects.cpp) [C data].
    const uint32_t rev = r.version({19, 20, 22}, "ObjectDir");
    o.rev = rev;
    // The Beatles' rev 22 (gd09 spec 2.5): the header's revision and type
    // first; after the sub-directories a u8 and the inline sub-directory
    // names (their bodies are cut out of the record by the milo parser).
    if (rev >= 22) {
        o.headerRev = r.i32();
        o.headerType = r.str();
    }
    uint32_t n = r.count(48);
    o.viewports.resize(n);
    for (auto& v : o.viewports) r.xfm(v);
    o.currentViewport = r.u32();
    if (rev >= 20) r.u8();
    o.proxyFile = r.str();
    o.subdirs = r.strs();
    o.inlineProxy = 0;
    if (rev >= 22) {
        r.u8();
        o.inlineSubdirs = r.strs();
    }
}

void objectDirPost(Rd& r, ObjectDirData& o, ObjectHeader& h) {
    if (o.rev >= 22) {
        o.postRef0 = r.str();
        o.postRef1 = r.str();
        h.revision = o.headerRev;
        h.type = o.headerType;
        h.hasProps = r.b();
        if (h.hasProps) h.props = r.array();
        if (h.revision > 0) h.note = r.str();
        return;
    }
    o.postRef0 = r.str();
    o.postRef1 = r.str();
    h = r.header();
}

void rndDirPost(Rd& r, ObjectDirData& o, ObjectHeader& h, RndDirData& d) {
    objectDirPost(r, o, h);
    r.version({4}, "Anim");
    d.anim.unknown = r.u32();
    d.anim.rate = r.u32();
    r.draw(d.draw);
    r.trans(d.trans);
    d.environment = r.str();
    d.testEvent = r.str();  // RB RndDir PostLoad RB 0x821B1278 (rev 10): the test event symbol [C]
}

// Character PreLoad RB 0x82307140 (rev 12) then RndDir PreLoad RB 0x821B1B28
// (rev 10) [C]; CompositeCharacter PreLoad RB 0x822E4260 reads its u32 9 first.
void characterPre(Rd& r, CharacterObj& c, bool readCompositeVersion) {
    if (readCompositeVersion) c.compositeRev = r.version({9, 18}, "CompositeCharacter");
    if (c.p9) r.version({8}, "P9Character");
    c.charRev = r.version({12, 15}, "Character");
    r.version({10}, "RndDir");
    objectDirPre(r, c.objectDir);
}

// CompositeCharacter rev 18 (Rock Band 2), its own fields after the
// Character's [C data: all 157 venue / loading-screen records and the six
// char/<gender>/gen/<gender>_<part>.milo directories read to their end]:
// u32, u8, u32, skin palette (skin.pal), u32, eye palette (eyes.pal), u32,
// the play flags (0x100410: kValidGuitar | kGenreBanger | 0x10 [I]), the
// gender, the tattoo palette, the skin shader texture, a symbol (<None>),
// two floats (0.5, 0.5) [names I].
void compositeRb2(Rd& r, CharacterObj& c) {
    r.u32();
    r.u8();
    r.u32();
    r.str();
    r.u32();
    r.str();
    r.u32();
    c.compositeFlags = r.u32();
    c.compositeGender = r.str();
    r.str();
    r.str();
    r.str();
    r.f();
    r.f();
}

// ---- clips

// rb2: Rock Band 2 (CharClipSamples rev 14) keeps 7 offsets, the six types
// pos .. rotz and the total (no delta rotations) [C data: 8295 records].
void bonesHeader(Rd& r, CharBonesSamples& s, bool rb2 = false) {
    s.revision = r.version({11, 12, 13, 14, 15, 16}, "CharBonesSamples");
    uint32_t n = r.count(8);
    s.bones.resize(n);
    for (auto& b : s.bones) {
        b.name = r.str();
        b.weight = r.f();
        b.type = CharBonesSamples::typeOf(b.name);
    }
    if (rb2) {
        for (int t = 0; t < 6; ++t) s.offs[size_t(t)] = r.u32();
        s.offs[9] = r.u32();
        for (int t = 6; t < 9; ++t) s.offs[size_t(t)] = s.offs[9];
    } else {
        for (auto& o : s.offs) o = r.u32();
    }
    s.compression = r.u32();
    s.count = r.u32();
    // Bones sorted by type, offsets agreeing with the names [C data].
    for (size_t i = 1; i < s.bones.size(); ++i)
        if (s.bones[i].type < s.bones[i - 1].type) bad("bone channels not sorted by type");
    for (int t = 0; t < 9; ++t) {
        uint32_t below = 0;
        for (const auto& b : s.bones) below += b.type < t ? 1 : 0;
        if (s.offs[size_t(t)] != below) bad("bone channel offsets disagree with the names");
    }
    if (s.offs[9] != n) bad("bone channel total disagrees");
    // RB CharBonesSamples header RB 0x82366080: (rev >= 12) a float list
    // (its use is not read yet [I]); (rev 14) a bool [C].
    if (s.revision >= 12) {
        s.frames.resize(r.count(4));
        for (float& f : s.frames) f = r.f();
    }
    if (s.revision == 14) r.b();
    s.offset.resize(n);
    int w = 0;
    for (size_t i = 0; i < n; ++i) {
        s.offset[i] = w;
        const int t = s.bones[i].type;
        w += t <= CharBonesSamples::kScale ? 3 : t == CharBonesSamples::kQuat ? 4 : 1;
    }
    s.width = w;
}

constexpr float kQuatScale = 3.051851e-05f;      // s16 / 32767 (0x8215d338)
constexpr float kRotScale = 0.0006103515625f;    // s16 -> radians (0x821a1a58)

// CharBonesSamples data RB 0x82364D10 (rev >= 15, the 360's native data):
// one raw block of count samples in the in-memory layout of RB 0x8231E378
// [C]: a position or scale is a vec3 padded to 16 bytes, a quaternion 4 s16
// (compressed) or 4 f32, a one-axis rotation s16 or f32, each sample padded
// to 16 bytes. The s16 scales are GH2's [I for RB].
// gd09 spec 4.8: compression 2 packs positions / scales as 3 s16 (x
// 0.039674062 = 1300/32767), quats 4 s16 / 32767 (>= 3: 4 s8 / 127),
// one-axis rotations s16 x 0.00061035 rad; each sample padded to 16 bytes.
// A `times` table (rev 16) maps uniform output frame i to a fractional
// sample position [I]: the samples are resampled to nTimes frames.
void bonesData16(Rd& r, CharBonesSamples& s) {
    const uint32_t comp = s.compression;
    size_t mem = 0;
    for (const auto& b : s.bones) {
        if (b.type <= CharBonesSamples::kScale) mem += comp >= 2 ? 6 : 16;
        else if (b.type == CharBonesSamples::kQuat) mem += comp >= 3 ? 4 : comp ? 8 : 16;
        else mem += comp ? 2 : 4;
    }
    const size_t sampleSize = (mem + 15) & ~size_t(15);
    if (sampleSize * s.count > r.left()) bad("sample data past the end");
    std::vector<float> raw(size_t(s.count) * size_t(s.width));
    float* out = raw.data();
    for (uint32_t k = 0; k < s.count; ++k) {
        const size_t start = r.pos();
        for (const auto& b : s.bones) {
            if (b.type <= CharBonesSamples::kScale) {
                if (comp >= 2) {
                    for (int i = 0; i < 3; ++i) *out++ = float(r.s16()) * 0.039674062f;
                } else {
                    for (int i = 0; i < 3; ++i) *out++ = r.f();
                    r.f();
                }
            } else if (b.type == CharBonesSamples::kQuat) {
                for (int i = 0; i < 4; ++i) *out++ = comp >= 3 ? float(int8_t(r.u8())) / 127.0f : comp ? float(r.s16()) * kQuatScale : r.f();
            } else {
                *out++ = comp ? float(r.s16()) * kRotScale : r.f();
            }
        }
        for (size_t used = r.pos() - start; used < sampleSize; ++used) r.u8();
    }
    static const bool timesLegacy = SDL_getenv("GD09_CLIPTIMES_LEGACY") != nullptr;
    if (s.frames.empty() || s.count == 0 || timesLegacy) {
        s.values = std::move(raw);
        return;
    }
    const size_t w = size_t(s.width), n = s.frames.size();
    s.values.assign(n * w, 0.0f);
    for (size_t i = 0; i < n; ++i) {
        const float t = std::clamp(s.frames[i], 0.0f, float(s.count - 1));
        const size_t a = size_t(t), b = std::min<size_t>(a + 1, s.count - 1);
        const float u = t - float(a);
        float* o = &s.values[i * w];
        for (size_t j = 0; j < w; ++j) o[j] = raw[a * w + j] + (raw[b * w + j] - raw[a * w + j]) * u;
        // Quats renormalised after the lerp.
        for (size_t bi = 0; bi < s.bones.size(); ++bi)
            if (s.bones[bi].type == CharBonesSamples::kQuat) {
                float* q = o + s.offset[bi];
                const float len = std::sqrt(q[0] * q[0] + q[1] * q[1] + q[2] * q[2] + q[3] * q[3]);
                if (len > 0) for (int k = 0; k < 4; ++k) q[k] /= len;
            }
    }
    s.count = uint32_t(n);
}

void bonesData(Rd& r, CharBonesSamples& s) {
    if (s.revision >= 16) return bonesData16(r, s);
    const bool c = s.compression != 0;
    size_t mem = 0;
    for (const auto& b : s.bones)
        mem += b.type <= CharBonesSamples::kScale ? 16 : b.type == CharBonesSamples::kQuat ? (c ? 8 : 16) : (c ? 2 : 4);
    const size_t sampleSize = (mem + 15) & ~size_t(15);
    if (sampleSize * s.count > r.left()) bad("sample data past the end");
    s.values.resize(size_t(s.count) * size_t(s.width));
    float* out = s.values.data();
    for (uint32_t k = 0; k < s.count; ++k) {
        const size_t start = r.pos();
        for (const auto& b : s.bones) {
            if (b.type <= CharBonesSamples::kScale) {
                for (int i = 0; i < 3; ++i) *out++ = r.f();
                r.f();  // padding
            } else if (b.type == CharBonesSamples::kQuat) {
                for (int i = 0; i < 4; ++i) *out++ = c ? float(r.s16()) * kQuatScale : r.f();
            } else {
                *out++ = c ? float(r.s16()) * kRotScale : r.f();
            }
        }
        for (size_t used = r.pos() - start; used < sampleSize; ++used) r.u8();
    }
}

// CharClip::Load RB 0x8231A480 (rev 9) [C]: GH2's rev 5 with the
// "relative" bool turned into an object name, a do_not_compress bool, a u32
// before the transitions, no enter / exit event strings, and each event's
// name before its frame.
void charClip(Rd& r, CharClipSamples& k) {
    k.clipRevision = r.version({9, 12}, "CharClip");
    k.header = r.header();
    k.startFrame = r.f();
    k.endFrame = r.f();
    k.framesPerSec = r.f();
    k.flags = r.u32();
    // C55 development aid: GD09_CLIPFLAGS=<substring> logs matching clips' flags.
    if (const char* cf = SDL_getenv("GD09_CLIPFLAGS"); cf && k.name.find(cf) != std::string::npos)
        SDL_Log("clipflags %s: 0x%08x", k.name.c_str(), unsigned(k.flags));
    k.playFlags = r.u32();
    k.blendWidth = r.f();
    k.range = r.f();
    k.relativeTo = r.str();
    k.relative = !k.relativeTo.empty();
    if (k.clipRevision >= 12) r.u32();  // gd09 CharClip 12 (spec 4.8): 2, or -1 on viseme clips
    k.doNotCompress = r.b();
    r.u32();  // the transitions' size [C RB 0x8231A480; meaning I]
    k.transitions.resize(r.count(4));
    for (auto& t : k.transitions) {
        t.dest = r.str();
        t.nodes.resize(r.count(8));
        for (auto& n : t.nodes) n.first = r.f(), n.second = r.f();
    }
    k.events.resize(r.count(8));
    for (auto& e : k.events) {
        e.script = r.str();
        e.frame = r.f();
    }
}

// CharClipSamples::Load RB 0x8234F8E0 (rev 13) [C]: the clip, then the full,
// one and third CharBonesSamples, each complete (version, header, data);
// GH2 stored the three headers first.
// RB2 rev 14 [C data: all 8295 disc records read to their end]: the full
// and the one sets only (no third), 7 type offsets each.
void readClipSamples(Rd& r, CharClipSamples& k, uint32_t v) {
    charClip(r, k);
    CharBonesSamples* sets[3] = {&k.full, &k.one, &k.third};
    for (auto* s : sets) {
        if (v >= 14 && s == &k.third) break;
        bonesHeader(r, *s, v >= 14);
        bonesData(r, *s);
    }
    // gd09 rev 15 (spec 4.8): the relative (face) clips' (bone, weight) list.
    if (v >= 15) {
        const uint32_t n = r.count(8);
        for (uint32_t i = 0; i < n; ++i) r.str(), r.f();
    }
}

// CharDriver PreLoad RB 0x82314B48 + PostLoad RB 0x823154E8 (rev 7) [C]:
// the clips path, and when it is empty the clips' object name; the u32
// "apply" where GH2 had a bool; then the first clip.
void readCharDriverBody(Rd& r, CharDriver& d, bool readVersion = true) {
    if (readVersion) r.version({7}, "CharDriver");
    d.header = r.header();
    d.weightable = weightable(r);
    d.bones = r.str();
    d.clips = r.str();
    if (d.clips.empty()) d.clipsObject = r.str();
    d.realign = r.b();
    d.apply = r.u32();
    d.starvedClip = r.str();
}

void readIKHand(Rd& r, CharIKHand& h) {
    h.header = r.header();
    h.weightable = weightable(r);
    h.hand = r.str();
    h.finger = r.str();
    h.targets = r.strs();
    h.orient = r.b();
    h.stretch = r.b();
    h.scalable = r.b();
    h.moveElbow = r.b();
    h.elbowSwing = r.f();  // rev 6
}

struct Decoder {
    uint32_t version;
    std::function<std::unique_ptr<Object>()> make;
    std::function<void(Rd&, Object&)> read;
    uint32_t version2 = ~0u;  // Rock Band 2's revision when it reads too (the record's o.version tells them apart)
    std::vector<uint32_t> more{};  // gd09 (r5 spec 1): further revisions the reader takes
};
// gd09 (r5 spec 1): the decoder also takes these revisions.
// GD09_CHARREV_LEGACY=1: the r5 revisions refused, as before.
Decoder also(Decoder d, std::initializer_list<uint32_t> revs) {
    static const bool legacy = SDL_getenv("GD09_CHARREV_LEGACY") != nullptr;
    if (!legacy) d.more.insert(d.more.end(), revs);
    return d;
}

template <class T> Decoder dec(uint32_t version, std::function<void(Rd&, T&)> fn) {
    return {version, [] { return std::make_unique<T>(); }, [fn](Rd& r, Object& o) { fn(r, static_cast<T&>(o)); }};
}
// RB1's revision and RB2's: fn gets the record's revision.
template <class T> Decoder dec2(uint32_t version, uint32_t version2, std::function<void(Rd&, T&, uint32_t)> fn) {
    return {version, [] { return std::make_unique<T>(); }, [fn](Rd& r, Object& o) { fn(r, static_cast<T&>(o), o.version); }, version2};
}

const std::map<std::string, Decoder>& charDecoders() {
    static const std::map<std::string, Decoder> m = {
        {"CharClipSamples", dec2<CharClipSamples>(13, 14, readClipSamples)},
        // CharBone::Load 0x8215FDF0 (rev 3).
        // RB2 rev 5 [C data: all 3950 disc records read to their end]: one
        // rotation type (2 quat, 5 rotz, 6 none [I: the bones that carry
        // no rotation channel]) and no delta type, the weight, then a
        // bone name (bone_R-tip.mesh on bone_R-tip_L-cymbal.mesh) [name I].
        {"CharBone", dec2<CharBone>(3, 5, [](Rd& r, CharBone& b, uint32_t v) {
             b.header = r.header();
             r.trans(b.trans);
             if (v >= 8) {
                 // gd09 rev 8 (spec 4.7) [C: 421/421]: position / scale /
                 // rotation contexts, a u32, the target, (context, weight) pairs.
                 b.position = r.u32() != 0;
                 b.scale = r.u32() != 0;
                 b.rotation = r.u32();
                 r.u32();
                 b.target = r.str();
                 const uint32_t n = r.count(8);
                 for (uint32_t i = 0; i < n; ++i) {
                     r.u32();
                     const float w = r.f();
                     if (i == 0) b.weight = w;
                 }
                 return;
             }
             b.position = r.b();
             b.scale = r.b();
             b.rotation = r.u32();
             if (v >= 5) {
                 if (b.rotation >= 6) b.rotation = 9;
                 b.weight = r.f();
                 b.target = r.str();
                 return;
             }
             b.deltaRotation = r.u32();
             b.weight = r.f();
         })},
        // CharClipGroup::Load 0x821775A8 (rev 1).
        // RB2 rev 2: + a u32 (0..3) [C data: 5458 records; meaning Q].
        {"CharClipGroup", dec2<CharClipGroup>(1, 2, [](Rd& r, CharClipGroup& g, uint32_t v) {
             g.header = r.header();
             g.clips = r.strs();
             g.flags = r.u32();
             if (v >= 2) r.u32();
         })},
        // CharClipFilter 0x82163F20: the object header only (its u32 1 is the header's revision).
        {"CharClipFilter", {1, [] { return std::make_unique<CharClipFilter>(); }, [](Rd&, Object&) {}}},
        // CharDriver Load 0x8216A728 / PreLoad 0x8216BE80 / PostLoad 0x8216C800 (rev 5).
        {"CharDriver", {7, [] { return std::make_unique<CharDriver>(); }, [](Rd& r, Object& o) {
             readCharDriverBody(r, static_cast<CharDriver&>(o), false);  // the dispatcher read the version
         }}},
        // CharDriverMidi Pre 0x82185590 (u32 3, CharDriver Pre), Post 0x82185600 (CharDriver Post, ObjPtr<CharClip>).
        // RB2 rev 4: + the MIDI parser's name (drums_kick, eq_bass_parser) [C data: 60 records].
        // gd09 rev 6 (r5 spec 1.5): + flag_parser, blend_override_pct [C 21/21].
        {"CharDriverMidi", also(dec2<CharDriverMidi>(3, 4, [](Rd& r, CharDriverMidi& d, uint32_t v) {
             readCharDriverBody(r, d);
             d.inactiveClip = r.str();  // RB PostLoad RB 0x823425A0: the MIDI clip [C]
             if (v >= 4) d.parser = r.str();
             if (v >= 6) d.flagParser = r.str(), d.blendOverridePct = r.f();
         }), {6})},
        // CharIKHand::Load 0x82174470 (rev 5).
        // RB2 rev 8: + two bools and a float (strum.ikhand: 0, 1, 0.5) [C data: 26 records; meaning Q].
        // gd09 rev 10 (r5 spec 1.4): the rev 8 layout [C 11/11].
        {"CharIKHand", also(dec2<CharIKHand>(6, 8, [](Rd& r, CharIKHand& h, uint32_t v) {
             readIKHand(r, h);
             if (v >= 8) h.alwaysIkElbow = r.b(), h.constrainWrist = r.b(), h.wristRadians = r.f();
         }), {10})},
        // gd09 CharIKFoot 5 (r5 spec 1.6): its CharIKHand 10 record (with its
        // own u32 10), other, data, data_index [C 2/2].
        {"CharIKFoot", dec<CharIKFoot>(5, [](Rd& r, CharIKFoot& f) {
             r.version({10}, "CharIKFoot's CharIKHand");
             readIKHand(r, f.hand);
             f.hand.alwaysIkElbow = r.b(), f.hand.constrainWrist = r.b(), f.hand.wristRadians = r.f();
             f.header = f.hand.header;
             f.other = r.str();
             f.data = r.str();
             f.dataIndex = r.u32();
         })},
        // CharIKMidi::Load 0x82184950 (rev 4).
        // RB2 rev 5: + anim_blend_weightable (fret_add.drv) and anim_blend_max
        // (1.0) (char IK spec 6.1).
        {"CharIKMidi", dec2<CharIKMidi>(4, 5, [](Rd& r, CharIKMidi& k, uint32_t v) {
             k.header = r.header();
             k.bone = r.str();
             if (v >= 5) k.animBlendWeightable = r.str(), k.animBlendMax = r.f();
         })},
        // CharHair::Load 0x8217FAF0 (rev 2).
        // CharHair::Load RB 0x8233BF30 (rev 9) [C]: eight parameters
        // (stiffness .. max_slack), strands (RB 0x8233A868: root, angle,
        // points RB 0x823372A0: pos, bone, length, radius, outer_radius,
        // side_length; two 3x3 matrices, a u32 hookup flag), simulate.
        // gd09 rev 10 / 11 (r5 spec 1.1) [C 108/108]: + rest_pos per point
        // (rev >= 10), + the Wind's name (rev 11).
        {"CharHair", also(dec2<CharHair>(9, 11, [](Rd& r, CharHair& h, uint32_t v) {
             h.rev = v;
             h.header = r.header();
             r.fs(h.params);
             h.strands.resize(r.count(8));
             for (auto& s : h.strands) {
                 s.root = r.str();
                 s.angle = r.f();
                 s.points.resize(r.count(20));
                 for (auto& p : s.points) {
                     r.fs(p.pos);
                     p.bone = r.str();
                     p.length = r.f();
                     p.radius = r.f();
                     p.f60 = r.f();  // outer_radius
                     p.f64 = r.f();  // side_length
                     if (v >= 10) r.fs(p.restPos), p.hasRestPos = true;
                 }
                 r.fs(s.baseMat);
                 r.fs(s.baseMat2);
                 s.hookupFlags = r.u32();
             }
             h.simulate = r.b();
             if (v >= 11) h.wind = r.str();
         }), {10})},
        // CharLookAt::Load 0x8216EBB0 (rev 3).
        // gd09 rev 4 / 5 (r5 spec 1.3) [C 90/90]: + u8, two floats (rev 4), source_radius (rev 5).
        {"CharLookAt", also(dec2<CharLookAt>(3, 5, [](Rd& r, CharLookAt& l, uint32_t v) {
             l.header = r.header();
             l.weightable = weightable(r);
             l.source = r.str();
             l.pivot = r.str();
             l.dest = r.str();
             r.fs(l.values);
             l.allowRoll = r.b();
             if (v >= 4) l.flag4 = r.b(), l.value4a = r.f(), l.value4b = r.f();
             if (v >= 5) l.sourceRadius = r.f();
         }), {4})},
        // CharEyes::Load RB 0x8232CB58 (rev 7) [C]: weightable, eyes as
        // (eye, upper lid, lower lid), interests, the face servo.
        // RB2 rev 8: + a weight object (look_at_camera.weight) [C data: 6 records].
        // gd09 rev 17 (r5 spec 1.2) [C 42/42]: interests are names only
        // (the (str, u32) list is rev 4..8); camera_weight (> 7),
        // default_interest_categories (> 9), view_direction (> 10),
        // head_lookat (> 11), max_extrapolation (> 12), max_look_angle (> 13),
        // six lid factors (> 14), two p9 floats (> 15), a u8 (> 16).
        {"CharEyes", also(dec2<CharEyes>(7, 8, [](Rd& r, CharEyes& e, uint32_t v) {
             e.header = r.header();
             e.weightable = weightable(r);
             const uint32_t n = r.count(12);
             for (uint32_t i = 0; i < n; ++i) {
                 e.eyes.push_back(r.str());
                 e.upperLids.push_back(r.str());
                 e.lowerLids.push_back(r.str());
             }
             if (v <= 8) {
                 e.interests.resize(r.count(8));
                 for (auto& i : e.interests) {
                     i.first = r.str();
                     i.second = r.u32();
                 }
             } else {
                 e.interests.resize(r.count(4));
                 for (auto& i : e.interests) i.first = r.str();
             }
             e.faceServo = r.str();
             if (v > 7) e.cameraWeight = r.str();
             if (v > 9) e.defaultInterestCategories = r.u32();
             if (v > 10) e.viewDirection = r.str();
             if (v > 11) e.headLookat = r.str();
             if (v > 12) e.maxExtrapolation = r.f();
             if (v > 13) e.maxLookAngleDeg = r.f();
             if (v > 14) r.fs(e.lid);
             if (v > 15) e.p9a = r.f(), e.p9b = r.f();
             if (v > 16) e.p9flag = r.b();
         }), {17})},
        // gd09 r5 spec 1.6: the classes the scene test had untyped [C on every record].
        {"CharInterest", dec<CharInterest>(6, [](Rd& r, CharInterest& c) {
             c.header = r.header();
             r.trans(c.trans);
             c.maxViewAngle = r.f(), c.priority = r.f(), c.minLookTime = r.f(), c.maxLookTime = r.f(), c.refractoryPeriod = r.f();
             c.dartRulesetOverride = r.str();
             c.categoryFlags = r.u32();
             c.overridesMinTargetDist = r.b();
             c.minTargetDistOverride = r.f();
         })},
        {"CharFaceServo", dec<CharFaceServo>(3, [](Rd& r, CharFaceServo& c) {
             c.header = r.header();
             c.clips = r.str(), c.blinkLeft = r.str(), c.blinkRight = r.str(), c.blinkLeft2 = r.str(), c.blinkRight2 = r.str();
         })},
        {"CharLipSyncDriver", dec<CharLipSyncDriver>(6, [](Rd& r, CharLipSyncDriver& c) {
             c.header = r.header();
             c.weightable = weightable(r);
             c.bones = r.str(), c.clips = r.str(), c.lipsync = r.str(), c.testClip = r.str();
             c.testWeight = r.f();
             c.overrideClip = r.str(), c.overrideOptions = r.str();
             c.applyOverrideAdditively = r.b();
             c.overrideWeight = r.f();
         })},
        {"CharEyeDartRuleset", dec<CharEyeDartRuleset>(1, [](Rd& r, CharEyeDartRuleset& c) {
             c.header = r.header();
             c.minRadius = r.f(), c.maxRadius = r.f(), c.onTargetAngleThresh = r.f();
             c.minDarts = r.u32(), c.maxDarts = r.u32();
             c.minSecsBetweenDarts = r.f(), c.maxSecsBetweenDarts = r.f(), c.minSecsBetweenSequences = r.f(), c.maxSecsBetweenSequences = r.f();
             c.scaleWithDistance = r.b();
             c.referenceDistance = r.f();
         })},
        {"CharIKHead", dec<CharIKHead>(3, [](Rd& r, CharIKHead& c) {
             c.header = r.header();
             c.weightable = weightable(r);
             c.head = r.str(), c.spine = r.str(), c.mouth = r.str(), c.target = r.str();
             c.targetRadius = r.f(), c.headMatWeight = r.f();
             c.offset = r.str();
             r.fs(c.offsetScale);
         })},
        {"CharSleeve", dec<CharSleeve>(0, [](Rd& r, CharSleeve& c) {
             c.header = r.header();
             c.sleeve = r.str(), c.topSleeve = r.str();
             c.inertia = r.f(), c.gravity = r.f(), c.stiffness = r.f(), c.range = r.f(), c.negLength = r.f(), c.posLength = r.f();
         })},
        {"Wind", dec<Wind>(1, [](Rd& r, Wind& w) {
             w.header = r.header();
             r.fs(w.prevailing);
             r.fs(w.random);
             w.timeLoop = r.f(), w.spaceLoop = r.f();
         })},
        // CharWeightSetter::Load 0x8218DFC0 (rev 3).
        // CharWeightSetter::Load RB 0x8234B6E0 (rev 5) [C]: offset, scale,
        // base_weight, beats_per_weight after the flags (GH2's invert bool is gone).
        // RB2 rev 7: + two weightable names (singalonginv.weight: singalong.weight, first;
        // left_hand_ik.weight: left_hand.weight, second) [C data: 49 records; I: rig.cpp Setter source / cap].
        {"CharWeightSetter", dec2<CharWeightSetter>(5, 7, [](Rd& r, CharWeightSetter& w, uint32_t v) {
             w.header = r.header();
             w.weightable = weightable(r);
             w.driver = r.str();
             w.flags = r.u32();
             w.offset = r.f();
             w.scale = r.f();
             w.baseWeight = r.f();
             w.beatsPerWeight = r.f();
             if (v >= 7) w.sourceWeight = r.str(), w.capWeight = r.str();
         })},
        // CharUpperTwist::Load 0x82182C00 (rev 1).
        {"CharUpperTwist", dec<CharUpperTwist>(1, [](Rd& r, CharUpperTwist& t) {
             t.header = r.header();
             t.upperArm = r.str();
             t.twist1 = r.str();
             t.twist2 = r.str();
         })},
        // CharForeTwist::Load 0x82182018 (rev 1).
        // CharForeTwist::Load RB 0x8233E670 (rev 2): + length_scale [C].
        {"CharForeTwist", dec<CharForeTwist>(2, [](Rd& r, CharForeTwist& t) {
             t.header = r.header();
             t.offset = r.f();
             t.hand = r.str();
             t.twist2 = r.str();
             t.lengthScale = r.f();
         })},
        // RB's small helpers [C: RB Load addresses in docs/formats.md].
        {"CharNeckTwist", dec<CharNeckTwist>(1, [](Rd& r, CharNeckTwist& t) {
             t.header = r.header();
             t.head = r.str();
             t.twist = r.str();
         })},
        {"CharTransCopy", dec<CharTransCopy>(1, [](Rd& r, CharTransCopy& t) {
             t.header = r.header();
             t.src = r.str();
             t.dest = r.str();
         })},
        // RB2 rev 3: + a bone list (the ankles), a bool and two floats (29, 36) [C data: 6 records; meaning Q].
        {"CharIKScale", dec2<CharIKScale>(1, 3, [](Rd& r, CharIKScale& t, uint32_t v) {
             t.header = r.header();
             t.weightable = weightable(r);
             t.dest = r.str();
             t.scale = r.f();
             if (v >= 3) t.bones = r.strs(), t.flag = r.b(), t.f0 = r.f(), t.f1 = r.f();
         })},
        {"CharGuitarString", dec<CharGuitarString>(0, [](Rd& r, CharGuitarString& t) {
             t.header = r.header();
             t.nut = r.str();
             t.bridge = r.str();
             t.bend = r.str();
             t.target = r.str();
         })},
        {"CharBonesBlender", dec<CharBonesBlender>(1, [](Rd& r, CharBonesBlender& t) {
             t.header = r.header();
             t.dest = r.str();
         })},
        {"CharPollGroup", dec<CharPollGroup>(1, [](Rd& r, CharPollGroup& t) {
             t.header = r.header();
             t.polls = r.strs();
         })},
        // CharCollide::Load RB 0x8232D9D0 (rev 3): trans, shape, radius, length, flags [C].
        // RB2 rev 5: + a u32 bit mask (1, 2, 16 .. 1024) and a float [C data: 2353 records; meaning Q].
        {"CharCollide", dec2<CharCollide>(3, 5, [](Rd& r, CharCollide& c, uint32_t v) {
             c.header = r.header();
             r.trans(c.trans);
             c.shape = r.u32();
             c.radius = r.f();
             // RB2 rev 5 (C44) [C data: every surveyed record's tail is six
             // words after the parent: shape, radius, two lengths, flags, a
             // second radius; e.g. female torso naked left_shoulder.coll
             // 3 / 2.5 / 0 / 2.0 / 0x10 / 2.5, right_shoulder 3 / 2.5 / -2.0 /
             // 0 / 0x20 / 2.5 (the mirror), back.coll 1 / 8 / 0 / 0 / 1 / 8].
             // The capsule runs from the first length to the second along the
             // collide's x; the flags are the hookup's (the hair strands'
             // hookup_flags). Read as rev 3 before, the flags took the second
             // length's float bits (0x40000000..) and the head's collides 0:
             // no hair strand ever hooked a collide ("0 hooked pairs").
             // GD09_COLLIDE5_LEGACY=1: read as before.
             static const bool legacy5 = SDL_getenv("GD09_COLLIDE5_LEGACY") != nullptr;
             if (v >= 5 && !legacy5) {
                 c.lengthStart = r.f();
                 c.length = r.f() - c.lengthStart;
                 c.flags = r.u32();
                 c.radius2 = r.f();
             } else {
                 c.length = r.f();
                 c.flags = r.u32();
                 if (v >= 5) r.u32(), r.f();
             }
         })},
        // CharCuff::Load RB 0x82334660 (rev 7) [C].
        // RB2 rev 8: + a mesh list (the skirt's meshes) [C data: 534 records].
        {"CharCuff", dec2<CharCuff>(7, 8, [](Rd& r, CharCuff& c, uint32_t v) {
             c.header = r.header();
             r.trans(c.trans);
             for (int i = 0; i < 3; ++i) c.radius[size_t(i)] = r.f(), c.offset[size_t(i)] = r.f();
             c.outerRadius = r.f();
             c.openEnd = r.b();
             c.bone = r.str();
             c.eccentricity = r.f();
             c.category = r.str();
             if (v >= 8) r.strs();
         })},
        // CharMeshHide::Load RB 0x8235CAE8 (rev 1) [C].
        {"CharMeshHide", dec<CharMeshHide>(1, [](Rd& r, CharMeshHide& c) {
             c.header = r.header();
             c.flags = r.u32();
             c.hides.resize(r.count(8));
             for (auto& h : c.hides) h.first = r.str(), h.second = r.u32();
         })},
        // OutfitConfig::Load RB 0x822F9DD0 (rev 3) [C]: colours (index,
        // materials: mat, primary / secondary palette, textures).
        {"OutfitConfig", dec<OutfitConfig>(3, [](Rd& r, OutfitConfig& c) {
             c.header = r.header();
             c.colors.resize(r.count(8));
             for (auto& col : c.colors) {
                 col.index = r.u32();
                 col.mats.resize(r.count(16));
                 for (auto& m : col.mats) {
                     m.mat = r.str();
                     m.primaryPalette = r.str();
                     m.secondaryPalette = r.str();
                     m.textures = r.strs();
                 }
             }
         })},
        // ColorPalette::Load RB 0x822F8038 (rev 1): RGBA colours [C].
        {"ColorPalette", dec<ColorPalette>(1, [](Rd& r, ColorPalette& c) {
             c.header = r.header();
             c.colors.resize(r.count(16));
             for (auto& col : c.colors) r.fs(col);
         })},
        // CharServoBone::Load 0x82188870, CharWalk::Load 0x82189F80 (rev 1): header only.
        {"CharServoBone", dec<CharServoBone>(1, [](Rd& r, CharServoBone& s) { s.header = r.header(); })},
        {"CharWalk", dec<CharWalk>(1, [](Rd& r, CharWalk& s) { s.header = r.header(); })},
        // CharPosConstraint::Load 0x82179178 (rev 2).
        {"CharPosConstraint", dec<CharPosConstraint>(2, [](Rd& r, CharPosConstraint& c) {
             c.header = r.header();
             c.targets = r.strs();
             c.src = r.str();
             r.fs(c.boxMin);
             r.fs(c.boxMax);
         })},
        // CharIKRod::Load 0x821806F8 (rev 2).
        {"CharIKRod", dec<CharIKRod>(2, [](Rd& r, CharIKRod& k) {
             k.header = r.header();
             k.leftEnd = r.str();
             k.rightEnd = r.str();
             k.destPos = r.f();
             k.sideAxis = r.str();
             k.vertical = r.b();
             k.dest = r.str();
             r.fs(k.xfm);
         })},
        // OutfitLoader PreLoad 0x8215B528 (rev 2).
        // OutfitLoader PreLoad RB 0x8230F488 (rev 3): GH2's without the category name [C].
        {"OutfitLoader", dec<OutfitLoader>(3, [](Rd& r, OutfitLoader& o) {
             o.header = r.header();
             o.path = r.str();
             o.categories.resize(r.u16());
             for (auto& c : o.categories) {
                 c.current = r.u8();
                 c.next = r.u8();
                 c.items.resize(r.u16());
                 for (auto& i : c.items) i.first = r.u8(), i.second = r.u8();
             }
         })},
        // FaceFxLipSyncServo v5 (Load 0x8218E378, PreLoad 0x8218FAF0, PostLoad 0x82192470).
        {"FaceFxLipSyncServo", dec<FaceFxLipSyncServo>(7, [](Rd& r, FaceFxLipSyncServo& s) {
             s.header = r.header();
             s.weightable = weightable(r);
             s.faceGraph = r.str();
             s.visemeSet = r.str();
             s.entries.resize(r.count(12));
             for (auto& e : s.entries) {
                 e.object = r.str();
                 e.axis = r.u32();
                 e.node = r.str();
             }
         })},
        // Character / BandCharacter in a venue's <v>_chars milo: Pre + RndDir PostLoad
        // (Character PostLoad 0x82157678 reads its own fields only for its own record).
        {"Character", dec2<CharacterObj>(12, 15, [](Rd& r, CharacterObj& c, uint32_t v) {
             c.charRev = v;
             r.version({10}, "RndDir");
             objectDirPre(r, c.objectDir);
             rndDirPost(r, c.objectDir, c.header, c.rnd);
         })},
        // gd09 P9Character rev 8 entries (chars.milo's george .. ringo,
        // proxies of char/<m>/<m>.milo): Character 15 as an entry (to the
        // RndDir), then the P9 fields when present (spec 4.6) [I: entries].
        {"P9Character", dec<CharacterObj>(8, [](Rd& r, CharacterObj& c) {
             c.p9 = true;
             c.charRev = r.version({15}, "Character");
             r.version({10}, "RndDir");
             objectDirPre(r, c.objectDir);
             rndDirPost(r, c.objectDir, c.header, c.rnd);
             if (r.left() >= 8) {
                 r.u32();
                 c.p9Tempo = r.str();
                 c.p9Era = r.str();
                 c.p9Song = r.str();
                 c.p9Venue = r.str();
                 r.u32();
                 c.p9Waypoint = r.str();
                 c.p9MicIk = r.str();
             }
         })},
        {"CompositeCharacter", dec2<CharacterObj>(9, 18, [](Rd& r, CharacterObj& c, uint32_t v) {
             c.composite = true;
             c.compositeRev = v;
             r.version({12}, "Character");
             r.version({10}, "RndDir");
             objectDirPre(r, c.objectDir);
             rndDirPost(r, c.objectDir, c.header, c.rnd);
             if (v >= 18) compositeRb2(r, c);
         })},
    };
    return m;
}

}  // namespace

std::string CharBonesSamples::boneOf(const std::string& channel) {
    const size_t dot = channel.rfind('.');
    return dot == std::string::npos ? channel : channel.substr(0, dot);
}

int CharBonesSamples::typeOf(const std::string& channel) {
    static const char* kTypes[] = {"pos", "scale", "quat", "rotx", "roty", "rotz", "drotx", "droty", "drotz"};
    const size_t dot = channel.rfind('.');
    const std::string suf = dot == std::string::npos ? channel : channel.substr(dot + 1);
    for (int i = 0; i < 9; ++i)
        if (suf == kTypes[i]) return i;
    return kNone;
}

std::string clipSetProxyFile(const Object& o) {
    try {
        size_t pos = 0;
        milo_order::Scope order(o.bigEndian);
        Rd r(o.record, pos);
        // gd09 C8: The Beatles' rev 24 (r4 4.6) too (the guitar rigging's
        // strum sets are proxies). GD09_P9STRUMSET_LEGACY=1: 17 / 23 only.
        static const bool legacy24 = SDL_getenv("GD09_P9STRUMSET_LEGACY") != nullptr;
        const uint32_t rev = r.version({17, 23, 24}, "CharClipSet");
        if (rev == 24 && legacy24) return {};
        ObjectDirData od;
        objectDirPre(r, od);
        return od.proxyFile;
    } catch (const std::exception&) {
        return {};
    }
}

CharClipSetData decodeClipSetDir(const Object& self, size_t clipCount) {
    CharClipSetData s;
    try {
        size_t pos = 0;
        milo_order::Scope order(self.bigEndian);
        Rd r(self.record, pos);
        // CharClipSet PreLoad RB 0x82352AE8 / PostLoad RB 0x82354500 (rev 17)
        // [C]: no blend width / play flags / default flags before the clips.
        // Rock Band 2 rev 23 [C data: 1150 of the disc's 1230 clip-set
        // directories checked by a parser over the top-level ones, the inline
        // rest by this decoder (chartest)]: a second bool after move_self,
        // and 21 bytes after the type's version, the same in every record
        // (three empty symbols, a u32 90, an empty symbol, a u8 0) [names I].
        const uint32_t rev = r.version({17, 23}, "CharClipSet");
        objectDirPre(r, s.objectDir);
        objectDirPost(r, s.objectDir, s.header);
        s.clips.resize(clipCount);
        for (auto& e : s.clips) {
            e.name = r.str();
            e.flags = r.u32();
            e.unknown = r.u32();
        }
        s.moveSelf = r.b();
        if (rev >= 23) r.b();
        s.recenter.targets = r.strs();
        s.recenter.average = r.strs();
        s.recenter.slide = r.b();
        s.type = r.str();
        s.typeVersion = r.u32();
        if (rev >= 23) r.str(), r.str(), r.str(), r.u32(), r.str(), r.u8();
        if (r.left() != 0) bad(std::to_string(r.left()) + " bytes left before the end marker");
        s.decoded = true;
    } catch (const std::exception& e) {
        s.error = e.what();
    }
    return s;
}

std::unique_ptr<CharacterObj> decodeCharacterDir(const Object& self) {
    auto c = std::make_unique<CharacterObj>();
    c->cls = self.cls;
    c->name = self.name;
    c->version = self.version;
    c->record = self.record;
    c->typed = true;
    c->own = true;
    c->composite = self.cls == "CompositeCharacter";
    c->p9 = self.cls == "P9Character";
    size_t pos = 0;
    milo_order::Scope order(self.bigEndian);
    c->bigEndian = self.bigEndian;
    Rd r(c->record, pos);
    characterPre(r, *c, c->composite);
    rndDirPost(r, c->objectDir, c->header, c->rnd);
    if (c->charRev >= 15) {
        // gd09 spec 4.6: Character rev 15's own fields [C: 403/403].
        c->lods.resize(r.count(12));
        for (auto& l : c->lods) {
            l.screenSize = r.f();
            l.group = r.str();
            r.str();
        }
        c->shadow = r.str();
        r.u8();
        c->sphereBase = r.str();  // driver (bone_pelvis.mesh)
        for (float& v : c->bounding) v = r.f();
        c->selfShadow = r.b();
        r.u32();  // force_lod
        r.version({10}, "CharacterTesting");
        auto& t = c->test;
        t.driver = r.str();
        t.clip1 = r.str();
        t.clip2 = r.str();
        t.teleportTo = r.str();
        t.walkPath = r.strs();
        t.showDistMap = r.str();
        t.transition = r.u32();
        t.cycleTransition = r.b();
        t.internalTransition = r.u32();
        t.b69 = r.b(), t.b6a = r.b(), t.b6b = r.b();
        t.sym6c = r.str();
        t.b70 = r.b(), t.b71 = r.b();
        t.u74 = r.u32();
        t.sym80 = r.str();
        r.u32();
        r.str();
        if (c->p9) {
            // P9Character rev 8 (spec 4.6) [C: 12/12].
            r.u32();
            c->p9Tempo = r.str();
            c->p9Era = r.str();
            c->p9Song = r.str();
            c->p9Venue = r.str();
            r.u32();
            c->p9Waypoint = r.str();
            c->p9MicIk = r.str();
        }
        if (r.left() != 0) bad(std::to_string(r.left()) + " bytes left in the Character record");
        c->decoded = true;
        return c;
    }
    c->lods.resize(r.count(8));
    for (auto& l : c->lods) {
        l.screenSize = r.f();
        l.group = r.str();
    }
    c->shadow = r.str();
    c->selfShadow = r.b();
    c->sphereBase = r.str();
    // RB rev 12 (PostLoad RB 0x8230AE00): the bounding sphere [C].
    for (float& v : c->bounding) v = r.f();
    // CharacterTest::Load RB 0x823607C0 (rev 8), the editor's block [C].
    auto& t = c->test;
    r.version({8}, "CharacterTest");
    t.driver = r.str();
    t.clip1 = r.str();
    t.clip2 = r.str();
    t.teleportTo = r.str();
    t.walkPath = r.strs();
    t.showDistMap = r.str();
    t.transition = r.u32();
    t.cycleTransition = r.b();
    t.internalTransition = r.u32();
    t.showFootsteps = r.u32();
    t.b69 = r.b();
    t.b6a = r.b();
    t.b6b = r.b();
    t.sym6c = r.str();
    t.b70 = r.b();
    t.b71 = r.b();
    t.u74 = r.u32();
    t.sym80 = r.str();
    t.f84 = r.f();
    if (c->composite && c->compositeRev >= 18) {
        compositeRb2(r, *c);
    } else if (c->composite) {  // CompositeCharacter PostLoad RB 0x822E6508's own fields [C order; names I]
        r.u32(), r.str(), r.u32(), r.str(), r.u32(), r.u32(), r.str(), r.str();
    }
    if (r.left() != 0) bad(std::to_string(r.left()) + " bytes left in the Character record");
    c->decoded = true;
    return c;
}

std::map<std::string, std::vector<float>> referencePose(const CharClipSamples& clip, float frame) {
    std::map<std::string, std::vector<float>> out;
    auto sampleSet = [&](const CharBonesSamples& h, float t) {
        const uint32_t n = h.count;
        if (n == 0) return;
        uint32_t i = 0;
        float f = 0;
        if (n >= 2) {
            const float x = std::min(std::max(t, 0.0f), 1.0f) * float(n - 1);
            i = std::min(uint32_t(x), n - 1);
            f = i < n - 1 ? x - float(i) : 0.0f;
        }
        const float* a = h.sample(i);
        const float* b = f > 0 ? h.sample(i + 1) : a;
        for (size_t k = 0; k < h.bones.size(); ++k) {
            const int t2 = h.bones[k].type;
            const int w = t2 <= CharBonesSamples::kScale ? 3 : t2 == CharBonesSamples::kQuat ? 4 : 1;
            std::vector<float> v(static_cast<size_t>(w), 0.0f);
            for (int j = 0; j < w; ++j) {
                const float p = a[h.offset[k] + j], q = b[h.offset[k] + j];
                v[size_t(j)] = p + (q - p) * f;
            }
            out[h.bones[k].name] = v;
        }
    };
    const float span = clip.endFrame - clip.startFrame;
    const float t = (frame - clip.startFrame) / (span != 0 ? span : 1.0f);
    sampleSet(clip.one, 0.0f);
    sampleSet(clip.full, t);
    for (auto& [name, v] : out)
        if (CharBonesSamples::typeOf(name) == CharBonesSamples::kQuat) {
            float l = std::sqrt(v[0] * v[0] + v[1] * v[1] + v[2] * v[2] + v[3] * v[3]);
            if (l == 0) l = 1;
            for (float& x : v) x /= l;
        }
    return out;
}

bool isCharClass(const std::string& cls) { return charDecoders().count(cls) != 0; }

std::unique_ptr<Object> makeCharObject(const std::string& cls) {
    auto it = charDecoders().find(cls);
    return it != charDecoders().end() ? it->second.make() : std::make_unique<Object>();
}

void readCharObject(Object& o, const Bytes& record, size_t& pos) {
    auto it = charDecoders().find(o.cls);
    if (it == charDecoders().end()) bad("no character decoder for " + o.cls);
    if (o.cls == "CharClipFilter") {
        // Only the object header: its revision is the record's first u32.
        pos = 0;
        o.header = readObjectHeaderAt(record, pos);
        return;
    }
    // gd09 (spec 4.8): CharClipSamples rev 15 reads with RB2's 14 path plus its tail.
    const bool gd09Clip = (o.cls == "CharClipSamples" && o.version == 15) || (o.cls == "CharBone" && o.version == 8);
    const auto& more = it->second.more;
    const bool gd09Rev = std::find(more.begin(), more.end(), o.version) != more.end();
    if (o.version != it->second.version && o.version != it->second.version2 && !gd09Clip && !gd09Rev)
        bad(o.cls + " version " + std::to_string(o.version) + " (decoder reads " + std::to_string(it->second.version) + ")");
    Rd r(record, pos);
    it->second.read(r, o);
}

}  // namespace scene
