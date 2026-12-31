// SPDX-License-Identifier: LicenseRef-GDE-PolyForm-NC-1.0.0-plus-terms
// Guitar Dream Engine, https://github.com/mbracali/prj-gd-engine. See LICENSE and LICENSE-ADDITIONAL-TERMS.md.
//
// gd09 C7: The Beatles at run time (docs/spec/gd09_r5_band_runtime.md).
//
// - Play selection (2): per member the play flags (kP9Play* mode bits, the
//   lean-in / lean-out bits), the song group (hist_clip_<m>, taken at the
//   next shot), the shot's override group, the instrument's base group
//   (mic_ / keys_ / sitar_ / sit / stand); Ringo plays main_add.drv (his
//   body_add `sit` group) while in a play mode and main.drv `still` under it.
// - Ringo's drumming and the guitars' strumming (3): the RINGO / GEORGE /
//   JOHN / PAUL parsers of config/midi_parsers.dta into the rigging's
//   CharDriverMidis (drum_hit, strum, strum_no_flags, midi_parser), each
//   hit `length` ahead with its blend blend_override_pct x length.
// - The face (4.1): the member's lip sync (songs/<s>: <m>.lipsync) at 30 fps
//   on the viseme set, the override face clip (face_clip_<m> at
//   face_weight_<m>), blinks onto the face servo's lid clips; look-at
//   weights (lookat_<m>).
// - dream_outfit (5.2).
#include <SDL3/SDL.h>

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <set>
#include <string>
#include <vector>

#include "char/char_objects.h"
#include "char/facefx.h"
#include "char/rb_midi_parser.h"
#include "data/game_data.h"
#include "data/midi.h"
#include "game/band.h"
#include "game/chart.h"
#include "game/world.h"
#include "scene/milo.h"
#include "script/script.h"

float bandDrumHandWeight(const std::string& g);  // rb_band.cpp

namespace {

bool envOn(const char* k) {
    const char* e = SDL_getenv(k);
    return e && *e && *e != '0';
}
bool startsWith(const std::string& s, const char* p) { return s.rfind(p, 0) == 0; }

// band_macros.dta kP9Play* [C].
constexpr uint32_t kP9RealtimeIdle = 0x1000, kP9Idle = 0x2000, kP9IdleMellow = 0x4000, kP9Mellow = 0x8000, kP9Normal = 0x10000,
                   kP9Energetic = 0x20000, kP9Hold = 0x40000;
constexpr uint32_t kP9Modes = 0x7f000, kP9Playing = 0x38000, kP9Singing = 0x100, kP9NotSinging = 0x200, kP9PlayAndAttitude = 0x7ff00;
constexpr uint32_t kP9DlcMask = 0xfff80cffu;

int memberIndex(const std::string& slot) {
    if (slot == "george") return 0;
    if (slot == "john") return 1;
    if (slot == "paul") return 2;
    if (slot == "ringo") return 3;
    return -1;
}

}  // namespace

bool Band::p9Legacy() {
    static const bool v = envOn("GD09_P9PLAY_LEGACY");
    return v;
}

struct P9Log {
    FILE* f = nullptr;
    ~P9Log() {
        if (f) std::fclose(f);
    }
};

struct Band::P9Member {
    uint32_t flags = kP9RealtimeIdle | kP9NotSinging;
    std::string songGroup, overrideGroup, oneShot, group, asked;
    std::string instrument;
    bool stand = false;
    chr::ClipDriver* active = nullptr;
    std::vector<chr::ClipSet*> sets;  // the `body` namespace: body, song, venue
    chr::ClipSet* bodyAdd = nullptr;
    scene::CharClipSamples* still = nullptr;
    std::set<std::pair<const chr::ClipDriver*, const chr::ClipSet*>> listed;
    // The face.
    std::shared_ptr<const facefx::RbLipSync> lip, blink;
    std::vector<std::string> names;
    std::vector<int> lipIx, blinkIx;
    int blinkName = -1, lLids = -1, rLids = -1;
    float blinkOffset = 0;
    std::string lipWeightOwner;
    std::string faceClip;
    bool faceAdd = false;
    float faceWeight = 0;
    float lookat = 0, sing = 0;
    std::string attention;
    std::vector<float> lastW;  // the last poll's viseme weights (the log)
    // Servo channels no main.drv set lists (the sticks' tips and pad
    // targets the hand dmidis add into limbs.blender): back to their bind
    // before each poll, else the additive strokes piled up frame on frame.
    std::vector<std::pair<int, std::array<float, 4>>> resetCh;
    std::vector<std::array<float, 4>> lastSet;
    bool primed = false;
    // The log: the last pose of every bone.
    std::vector<std::array<float, 9>> lastRot;
};

// ---- assembly ---------------------------------------------------------------

// r4 5.2 / r5 2.2 / 3: the member's clip sets beyond main.drv's body: the
// song and venue clip milos (one `body` namespace), Ringo's body_add on
// main_add.drv, his sticks and kit pieces on the rigging's dmidis.
void Band::p9Assemble(Member& m) {
    // r5 spec 5.1: the hair's Wind sampler (world.wind when the hair names none).
    static const bool windLegacy = envOn("GD09_P9WIND_LEGACY");
    if (p9m_.empty() && !windLegacy)
        chr::setHairWind([this](const std::string& name, const float* pos, double t, float* out) {
            const scene::Wind* w = world_.venue().find<scene::Wind>(name.empty() ? std::string("world.wind") : name);
            if (!w && !name.empty()) w = world_.venue().find<scene::Wind>("world.wind");
            if (!w) return false;
            // noise(x): linear in a 1025-entry table of uniform -1..1 values at fmod(x, 1) [I: the table's contents].
            static const std::vector<float> table = [] {
                std::vector<float> v(1025);
                uint32_t r = 0x57494e44u;
                for (float& x : v) r = r * 1664525u + 1013904223u, x = float(r >> 8) / float(1u << 24) * 2.0f - 1.0f;
                return v;
            }();
            auto noise = [&](double x) {
                double f = std::fmod(x, 1.0);
                if (f < 0) f += 1;
                const double p = f * 1024.0;
                const size_t i = std::min<size_t>(size_t(p), 1023);
                const float a = float(p - double(i));
                return table[i] * (1 - a) + table[i + 1] * a;
            };
            static const float kRate[3] = {1.0f, 0.773437f, 1.38484f}, kSeed[3] = {0.0f, 0.3384f, 0.66844f};
            const float tl = w->timeLoop != 0 ? 1.0f / w->timeLoop : 0.0f, sl = w->spaceLoop != 0 ? 1.0f / w->spaceLoop : 0.0f;
            for (int i = 0; i < 3; ++i)
                out[i] = noise(double(tl * kRate[i]) * t + double(sl * kRate[i] * pos[i]) + kSeed[i]) * w->random[size_t(i)] + w->prevailing[size_t(i)];
            return true;
        });
    auto st = std::make_shared<P9Member>();
    p9m_[&m] = st;
    chr::Character& c = *m.character;
    const std::string era = config_.p9Era.empty() ? "early" : config_.p9Era;
    const std::string tempo = config_.p9Tempo.empty() ? "medium" : config_.p9Tempo;
    chr::ClipDriver* main = c.mainDriver();
    if (main && main->clipSet()) st->sets.push_back(main->clipSet());
    auto addSet = [&](const std::string& rel) {
        chr::ClipSet* s = clips_->get("", rel);
        if (s && main) c.addSetChannels(main, s), st->listed.insert({main, s});
        if (s) st->sets.push_back(s);
        if (log) SDL_Log("band: p9 %s clip set %s: %s", m.slot.c_str(), rel.c_str(), s ? "loaded" : "none");
    };
    if (!config_.p9SongClips.empty() && config_.p9SongClips != "none") addSet("char/" + m.slot + "/song/" + config_.p9SongClips + ".milo");
    if (!config_.p9Venue.empty()) addSet("char/" + m.slot + "/venue/" + config_.p9Venue + ".milo");
    // body_keys / body_sitar (r4 5.2): keys_<tempo> / sitar_<tempo> when an
    // instrument slot holds a keyboard / sitar [I: the names that count].
    {
        const int mi0 = memberIndex(m.slot);
        bool keys = false, sitar = false;
        if (mi0 >= 0)
            for (const std::string& in : config_.p9Instruments[size_t(mi0)]) {
                if (startsWith(in, "piano") || startsWith(in, "organ") || startsWith(in, "keys") || in.find("harmonium") != std::string::npos) keys = true;
                if (startsWith(in, "sitar")) sitar = true;
            }
        if (envOn("GD09_P9NOKEYS")) keys = sitar = false;  // debug aid
        if (keys && data_.exists(scene::miloArkPath("char/" + m.slot + "/body/keys_" + tempo + ".milo"))) addSet("char/" + m.slot + "/body/keys_" + tempo + ".milo");
        if (sitar && data_.exists(scene::miloArkPath("char/" + m.slot + "/body/sitar_" + tempo + ".milo"))) addSet("char/" + m.slot + "/body/sitar_" + tempo + ".milo");
    }
    // The character's own `still` (main.drv's set before the body replaced it).
    c.forEachObject([&](scene::Object& o) {
        if (!st->still && o.name == "still")
            if (auto* cs = o.as<scene::CharClipSamples>()) st->still = cs;
    });
    // The drivers whose clips the outfits name (the rigging's).
    for (const auto& o : c.dir().objects) {
        auto* dv = o->as<scene::CharDriver>();
        if (!dv) continue;
        chr::ClipDriver* d = c.driver(o->name);
        if (!d || d->clipSet()) continue;
        const std::string want = dv->clips.empty() ? dv->clipsObject : dv->clips;
        chr::ClipSet* set = nullptr;
        if (want == "body_add") set = clips_->get("", "char/" + m.slot + "/body_add/drum_add_" + era + "_" + tempo + ".milo");
        else if (want == "stick_left" || want == "stick_right") set = clips_->get("", "char/rigging/drum/" + want + "_" + tempo + ".milo");
        if (!set && !want.empty()) {
            if (const scene::Directory* sub = c.proxyDir(want)) {
                p9Sets_.push_back(std::make_unique<chr::ClipSet>(const_cast<scene::Directory&>(*sub), m.miloPath + ":" + want));
                set = p9Sets_.back().get();
            }
        }
        if (!set && !want.empty()) {
            // A proxy object: its file by name under char/rigging/drum, char/rigging.
            std::string proxy;
            c.forEachObject([&](scene::Object& x) {
                if (proxy.empty() && x.name == want && x.cls == "CharClipSet") proxy = scene::clipSetProxyFile(x);
            });
            std::string base = proxy.substr(proxy.find_last_of('/') == std::string::npos ? 0 : proxy.find_last_of('/') + 1);
            for (const char* dirp : {"char/rigging/drum/", "char/rigging/"})
                if (!set && !base.empty() && data_.exists(scene::miloArkPath(std::string(dirp) + base))) set = clips_->get("", std::string(dirp) + base);
            if (log) SDL_Log("band: p9 %s %s clips %s proxy '%s'", m.slot.c_str(), o->name.c_str(), want.c_str(), proxy.c_str());
        }
        if (!set) {
            // The outfit milo holding the driver: its own clips (the guitar
            // rigging's strum / open / chord groups) [I].
            c.forEachRoot([&](scene::Directory& root) {
                if (set || &root == &c.dir()) return;
                bool has = false;
                for (const auto& x : root.objects) has = has || x->name == o->name;
                if (!has) return;
                p9Sets_.push_back(std::make_unique<chr::ClipSet>(root, m.miloPath + ":" + root.name));
                set = p9Sets_.back().get();
            });
        }
        if (set) {
            d->setClipSet(set);
            c.addSetChannels(d, set);
            if (o->name == "main_add.drv") st->bodyAdd = set;
        }
        if (log) SDL_Log("band: p9 %s driver %s clips '%s': %s", m.slot.c_str(), o->name.c_str(), want.c_str(), set ? set->path().c_str() : "none");
    }
    // [I] The guitar rigging's IK (fret / strum / hand ikhands, fret.ikmidi)
    // reaches for the instrument's targets; the port does not place the
    // instrument at the hands' rest, so the IK is off for the guitarists.
    // GD09_P9GUITARIK=1: on (the arms stretch, the hair with them).
    // Ringo's hand / foot IK stays on: the strokes reach the pads through it
    // (the servo channel reset below keeps the stick tips from drifting).
    // GD09_P9DRUMIK_OFF=1: off (the hands then hold still).
    if ((m.slot != "ringo" && !envOn("GD09_P9GUITARIK")) || (m.slot == "ringo" && envOn("GD09_P9DRUMIK_OFF")))
        for (const auto& o : c.dir().objects)
            if (o->as<scene::CharIKHand>() || o->as<scene::CharIKMidi>()) c.rig().setEnabled(o->name, false);
    // The instrument (inst0) and the stand flag [I: the guitarists stand, the drummer sits].
    const int mi = memberIndex(m.slot);
    if (mi >= 0 && !config_.p9Instruments[size_t(mi)].empty()) st->instrument = config_.p9Instruments[size_t(mi)].front();
    st->stand = m.slot != "ringo";
    p9SetupFace(m);
}

// ---- play selection (r5 2) --------------------------------------------------

namespace {
// The base group by the loaded instrument (2.2) [C].
std::string baseGroup(const std::string& inst, bool stand, const std::string& slot) {
    std::string g;
    if (inst.empty() || inst == "none" || inst == "mic") g = "mic_";
    else if (startsWith(inst, "piano")) g = "keys_";
    else if (startsWith(inst, "sitar")) g = "sitar_";
    // [I] the drum and the guitars: a drum instrument sits.
    if (slot == "ringo" && (g.empty() || g == "mic_") && !startsWith(inst, "mic")) return "sit";
    return g + (stand ? "stand" : "sit");
}
}  // namespace

void Band::p9PlayGroup(Member& m, const std::string& groupName, bool restart) {
    auto& st = *p9m_[&m];
    chr::Character& c = *m.character;
    chr::ClipDriver* main = c.mainDriver();
    chr::ClipDriver* add = c.driver("main_add.drv");
    std::string group = groupName;
    // Wanted flags (2.3 step 2).
    uint32_t wanted = st.flags;
    if (group == "realtime_idle") wanted = (wanted & ~kP9Modes) | kP9RealtimeIdle;
    if (startsWith(group, "song_dlc")) wanted &= kP9DlcMask;
    // The active driver (2.2).
    const bool useAdd = add && st.bodyAdd && group == "sit" && (st.flags & kP9Playing);
    chr::ClipDriver* d = useAdd ? add : main;
    if (!d) return;
    const bool driverChanged = d != st.active;
    st.active = d;
    // The set holding the group.
    chr::ClipSet* set = nullptr;
    scene::CharClipGroup* g = nullptr;
    if (useAdd) {
        set = st.bodyAdd, g = set->group(group);
    } else {
        for (chr::ClipSet* s : st.sets)
            if (s && (g = s->group(group))) {
                set = s;
                break;
            }
    }
    if (!g) {
        // Not in the namespace: the base group, then stand / sit [I].
        const std::string base = baseGroup(st.instrument, st.stand, m.slot);
        for (const std::string& alt : {base, std::string(st.stand ? "stand" : "sit")})
            if (alt != group)
                for (chr::ClipSet* s : st.sets)
                    if (s && !g && (g = s->group(alt))) set = s, group = alt;
        if (!g) {
            if (log) SDL_Log("band: p9 %s: no group %s", m.slot.c_str(), groupName.c_str());
            return;
        }
    }
    st.group = group;
    st.asked = groupName;
    // The other driver plays `still` (2.2).
    if (add && st.bodyAdd && main) {
        chr::ClipDriver* other = d == main ? add : main;
        scene::CharClipSamples* still = nullptr;
        if (other == main) still = st.still;
        else if (st.bodyAdd) still = st.bodyAdd->clip("still");
        if (!still && other->clipSet()) still = other->clipSet()->clip("still");
        if (still && other->firstPlaying() != still) other->playClip(still, 0);
    }
    const scene::CharClipSamples* cur = d->firstPlaying();
    // Keep (2.3 step 3): the group's keep flag [I: flags bit 1] and the clip in it.
    if (!restart && !driverChanged && (g->flags & 2) && cur && set->groupHas(*g, cur)) return;
    scene::CharClipSamples* clip = nullptr;
    if (!st.oneShot.empty()) {
        for (chr::ClipSet* s : st.sets)
            if (s && !clip) clip = s->clip(st.oneShot);
        st.oneShot.clear();
    }
    if (!clip) clip = set->nextMatching(*g, wanted);
    if (!clip) clip = set->nextMatching(*g, wanted & kP9Modes);
    if (!clip) clip = set->next(*g);
    if (!clip) return;
    if (st.listed.insert({d, set}).second) c.addSetChannels(d, set);
    d->playClip(clip, 0);
    if (onClip) onClip(beat_, m.slot, clip->name);
    if (log) SDL_Log("band: p9 %8.2f %s %s group %s clip %s (flags %#x, wanted %#x)", beat_, m.slot.c_str(), d->name().c_str(), group.c_str(), clip->name.c_str(), clip->flags, wanted);
}

// 2.3: the group (override, else song group, else base); a new clip when
// forced, when the driver changes, when the playing clip has no wanted mode
// or singing bit, or when it ended.
void Band::p9Repick(Member& m, bool force) {
    auto& st = *p9m_[&m];
    const std::string group = !st.overrideGroup.empty() ? st.overrideGroup : !st.songGroup.empty() ? st.songGroup : baseGroup(st.instrument, st.stand, m.slot);
    chr::Character& c = *m.character;
    chr::ClipDriver* add = c.driver("main_add.drv");
    const bool useAdd = add && st.bodyAdd && group == "sit" && (st.flags & kP9Playing);
    chr::ClipDriver* d = useAdd ? add : c.mainDriver();
    if (!force && d == st.active && d && group == st.asked) {
        const scene::CharClipSamples* cur = d->firstPlaying();
        uint32_t wanted = st.flags;
        if (startsWith(group, "song_dlc")) wanted &= kP9DlcMask;
        // [I] "none of the wanted bits": no mode bit or no singing bit in common.
        const bool flagsOk = !cur || !(wanted & kP9Modes) || ((cur->flags & wanted & kP9Modes) && (!(wanted & 0x300) || (cur->flags & wanted & 0x300)));
        bool ended = !cur;
        if (!d->chain().empty()) {
            const auto& n = d->chain().back();
            if (n.clip) ended = n.frame >= n.clip->endFrame - std::max(1.0f, n.clip->blendWidth);
        }
        if (flagsOk && !ended) return;
    }
    p9PlayGroup(m, group, force);
}

void Band::p9Key(const std::string& prop, const std::string& sym, float value) {
    const size_t us = prop.rfind('_');
    if (us == std::string::npos) return;
    const std::string who = prop.substr(us + 1), key = prop.substr(0, us + 1);
    Member* m = member(who);
    if (!m || !m->character || !p9m_.count(m)) return;
    auto& st = *p9m_[m];
    if (key == "body_") {
        static const std::map<std::string, uint32_t> modes = {{"idle_realtime", kP9RealtimeIdle}, {"idle", kP9Idle},      {"idle_mellow", kP9IdleMellow},
                                                              {"play_mellow", kP9Mellow},          {"play", kP9Normal},    {"play_energetic", kP9Energetic},
                                                              {"hold", kP9Hold}};
        if (auto it = modes.find(sym); it != modes.end()) {
            st.flags = (st.flags & ~kP9Modes) | it->second;  // set_play
            p9Repick(*m, false);
        } else if (sym == "lean_in" || sym == "lean_out") {
            st.flags = (st.flags & ~0x300u) | (sym == "lean_in" ? kP9Singing : kP9NotSinging);  // set_leanin
            p9Repick(*m, false);
        } else if (sym == "step_in" || sym == "step_out") {
            st.oneShot = sym + "2";
            p9Repick(*m, true);
        } else if (startsWith(sym, "inst")) {
            const int mi = memberIndex(who);
            const std::string slot = sym.substr(4);
            if (slot == "_mic") st.instrument.clear();
            else if (mi >= 0 && !slot.empty() && std::isdigit(static_cast<unsigned char>(slot[0]))) {
                const auto& l = config_.p9Instruments[size_t(mi)];
                const size_t k = size_t(slot[0] - '0');
                st.instrument = k < l.size() ? l[k] : std::string();
            }
            p9Repick(*m, false);
        } else if (sym == "hide_on" || sym == "hide_off") {
            m->character->visible = sym == "hide_off";
        }
        if (log) SDL_Log("band: p9 %8.2f %s body %s (flags %#x)", beat_, who.c_str(), sym.c_str(), st.flags);
    } else if (key == "hist_clip_") {
        st.songGroup = sym;  // taken at the next shot (2.5)
    } else if (key == "face_clip_") {
        std::string c = sym;
        st.faceAdd = false;
        if (startsWith(c, "ADD_")) c = c.substr(4), st.faceAdd = true;
        else if (startsWith(c, "BLEND_")) c = c.substr(6);
        st.faceClip = c;
    } else if (key == "face_weight_") {
        st.faceWeight = value;
    } else if (key == "lookat_") {
        st.lookat = value;
        static const bool lookLegacy = envOn("GD09_P9LOOKAT_LEGACY");
        if (!lookLegacy) {
            m->character->rig().setWeight("head.lookat", value);
            m->character->rig().setWeight("neck.lookat", 0.5f * value);
        }
    } else if (key == "sing_") {
        st.sing = value;
        m->character->rig().setWeight("mic.ikhead", value);
    } else if (key == "attention_") {
        if (sym != "blank") st.attention = sym;
    }
}

void Band::p9ShotStart(const scene::BandCamShot& shot) {
    if (p9Legacy()) return;
    std::map<std::string, std::string> groups;
    for (const auto& tg : shot.bandTargets) groups[tg.target] = tg.anim;
    for (auto& mp : members_) {
        Member& m = *mp;
        if (!p9m_.count(&m) || !m.character) continue;
        auto& st = *p9m_[&m];
        auto it = groups.find(m.slot);
        const std::string grp = it == groups.end() ? std::string() : it->second;
        // override_group (2.5): empty = song group, else base.
        const bool changed = grp != st.overrideGroup || (grp.empty() && !st.songGroup.empty() && st.group != st.songGroup);
        st.overrideGroup = grp;
        if (changed && entered_) p9Repick(m, !grp.empty());
    }
}

// ---- parsers (r5 3) ---------------------------------------------------------

namespace {
// A parser's sink on a member's rigging object.
class P9Part : public ScriptObject {
public:
    enum Kind { kDriverMidi, kIkMidi, kDrumPlay };
    P9Part(Band& band, Band::Member& m, Kind kind, std::string object, float pct, std::function<uint32_t()> flags,
           std::function<bool(const std::string&, scene::CharClipSamples*, float, float)> play)
        : ScriptObject(m.slot + ":" + object, "P9Part"), m_(m), kind_(kind), object_(std::move(object)), pct_(pct), flags_(std::move(flags)), play_(std::move(play)) {
        (void)band;
    }
    bool handleNative(Interp& in, const std::string& msg, std::vector<Value>& args, Value& r) override {
        auto val = [&](size_t k) { return k < args.size() ? in.evalValue(args[k]) : Value::integer(0); };
        auto str = [&](size_t k) {
            const Value v = val(k);
            return v.isText() ? v.s : v.type == Value::Type::Object && v.object ? v.object->name() : v.str();
        };
        auto num = [&](size_t k) {
            const Value v = val(k);
            return v.isNumber() ? v.number() : 0.0f;
        };
        r = Value::integer(0);
        chr::Character& c = *m_.character;
        if (kind_ == kIkMidi) {
            if (msg == "new_spot") c.rig().newSpot(object_, str(0), num(1));
            return msg == "new_spot";
        }
        if (kind_ == kDrumPlay) {
            if (msg != "drum_lhand" && msg != "drum_rhand") return false;
            (msg == "drum_lhand" ? lhand_ : rhand_) = bandDrumHandWeight(str(0));
            c.rig().setSetter(object_, "base_weight", lhand_ * rhand_);
            return true;
        }
        chr::ClipDriver* d = c.driver(object_);
        chr::ClipSet* set = d ? d->clipSet() : nullptr;
        if (!set) return true;
        scene::CharClipSamples* clip = nullptr;
        if (msg == "midi_parser") {
            clip = set->clip(str(0));
            if (!clip)
                if (scene::CharClipGroup* g = set->group(str(0))) clip = set->next(*g);
        } else if (msg == "drum_lhand" || msg == "drum_rhand" || msg == "strum_no_flags") {
            // drum_hit / strum_no_flags: the group's get_clip, no flags.
            if (scene::CharClipGroup* g = set->group(str(0))) clip = set->next(*g);
        } else if (msg == "strum") {
            // strum: the play flags & kP9PlayAndAttitudeFlags, else get_clip.
            if (scene::CharClipGroup* g = set->group(str(0))) {
                clip = set->nextMatching(*g, flags_() & kP9PlayAndAttitude);
                if (!clip) clip = set->next(*g);
            }
        } else {
            return false;
        }
        if (clip) play_(object_, clip, num(1), pct_);
        return true;
    }

private:
    Band::Member& m_;
    Kind kind_;
    std::string object_;
    float pct_ = 1;
    std::function<uint32_t()> flags_;
    std::function<bool(const std::string&, scene::CharClipSamples*, float, float)> play_;
    float lhand_ = 1, rhand_ = 1;
};
}  // namespace

void Band::p9LoadSong(const MidiFile& midi, const Song* song) {
    song_ = song;
    struct Hook {
        Member* m;
        P9Part::Kind kind;
        std::string object, parser;
        float pct;
    };
    std::vector<Hook> hooks;
    for (auto& mp : members_) {
        Member& m = *mp;
        if (!m.character || !p9m_.count(&m)) continue;
        const bool drum = m.slot == "ringo";
        for (const auto& o : m.character->dir().objects) {
            if (auto* dm = o->as<scene::CharDriverMidi>()) {
                std::string parser = dm->parser;
                // P9Character guitar enter: the member's parsers [I: <m>_<kind>, their names in midi_parsers.dta].
                if (!drum) {
                    if (o->name == "strum.dmidi") parser = m.slot + "_strum";
                    else if (o->name == "fret.dmidi") parser = m.slot + "_fret";
                    else if (o->name == "string_hi.dmidi") parser = m.slot + "_string_hi";
                    else if (o->name == "string_low.dmidi") parser = m.slot + "_string_low";
                }
                if (!parser.empty()) hooks.push_back({&m, P9Part::kDriverMidi, o->name, parser, dm->blendOverridePct > 0 ? dm->blendOverridePct : 1.0f});
            } else if (o->as<scene::CharIKMidi>() && !drum) {
                hooks.push_back({&m, P9Part::kIkMidi, o->name, m.slot + "_fret_pos", 1});
            } else if (auto* ws = o->as<scene::CharWeightSetter>(); ws && ws->header.type == "drummer_play") {
                hooks.push_back({&m, P9Part::kDrumPlay, o->name, "drums_left_hand", 1});
                hooks.push_back({&m, P9Part::kDrumPlay, o->name, "drums_right_hand", 1});
            }
        }
    }
    std::vector<std::string> names;
    for (const Hook& h : hooks)
        if (std::find(names.begin(), names.end(), h.parser) == names.end()) names.push_back(h.parser);
    if (names.empty()) return;
    rbParsers_ = std::make_unique<RbMidiParserSet>(world_.interp(), data_, names);
    rbParsers_->load(midi, song);
    for (const Hook& h : hooks) {
        RbMidiParser* p = rbParsers_->find(h.parser);
        if (!p) {
            problems_.push_back(h.m->slot + ": no parser " + h.parser);
            continue;
        }
        ScriptObject* part = nullptr;
        for (auto& e : h.m->rbParts)
            if (e->name() == h.m->slot + ":" + h.object) part = e.get();
        if (!part) {
            Member* mm = h.m;
            auto flags = [this, mm] { return p9m_.count(mm) ? p9m_[mm]->flags : 0u; };
            auto play = [this, mm](const std::string& drv, scene::CharClipSamples* clip, float length, float pct) {
                static const bool pctLegacy = envOn("GD09_P9BLENDPCT_LEGACY");
                const bool ok = rbDriverClip(*mm, drv, clip, length, pctLegacy ? 1.0f : pct);
                if (p9Log_ && p9Log_->f && song_) {
                    // The hit's time: frame 0 lands `length` from now (beats, or seconds for a realtime clip).
                    const double div = song_->tempo.division();
                    const double now = song_->tempo.tickToMs(beat_ * div);
                    const bool rt = clip->playFlags & 0x200;  // kPlayRealTime [I]
                    const double at = rt ? now + double(length) * 1000.0 : song_->tempo.tickToMs((beat_ + double(length)) * div);
                    std::fprintf(p9Log_->f, "hit %s %s %s %.1f %.1f\n", mm->slot.c_str(), drv.c_str(), clip->name.c_str(), now, at);
                }
                return ok;
            };
            h.m->rbParts.push_back(std::make_unique<P9Part>(*this, *h.m, h.kind, h.object, h.pct, flags, play));
            part = h.m->rbParts.back().get();
        }
        p->addSink(part);
        if (log) SDL_Log("band: p9 %s %s <- %s (%zu events, pct %.2f)", h.m->slot.c_str(), h.object.c_str(), h.parser.c_str(), p->events().size(), double(h.pct));
    }
}

void Band::p9Enter(Member& m) {
    if (!p9m_.count(&m)) return;
    auto& st = *p9m_[&m];
    chr::Character& c = *m.character;
    for (const auto& d : c.drivers())
        if (chr::ClipSet* set = d->clipSet()) set->shuffleGroups(rng_);  // CHAR_ENTER_COMMON randomize_groups [I]
    // drum enter: the hands play `ready` (3.2).
    for (const char* h : {"right_hand.dmidi", "left_hand.dmidi"})
        if (chr::ClipDriver* d = c.driver(h); d && d->clipSet())
            if (scene::CharClipSamples* ready = d->clipSet()->clip("ready")) d->playClip(ready, 0);
    // guitar sync_objects: fret.dmidi all_up, strum.dmidi open_strum_clip.
    if (chr::ClipDriver* d = c.driver("fret.dmidi"); d && d->clipSet())
        if (scene::CharClipSamples* a = d->clipSet()->clip("all_up")) d->playClip(a, 0);
    // The channels main.drv never writes (see resetCh) [I: RB's servo
    // rebuilds them each frame]. GD09_P9CHANRESET_LEGACY=1: kept.
    if (!envOn("GD09_P9CHANRESET_LEGACY")) {
        chr::Bones mainCh;
        for (chr::ClipSet* s : st.sets)
            if (s) s->listChannels(mainCh, s->data().moveSelf);
        if (chr::ClipDriver* d = c.mainDriver(); d && d->clipSet()) d->clipSet()->listChannels(mainCh, false);
        auto& ch = c.bones().channels();
        for (size_t i = 0; i < ch.size(); ++i) {
            if (mainCh.find(ch[i].name) >= 0 || startsWith(ch[i].name, "bone_facing")) continue;
            std::array<float, 4> v;
            std::copy(std::begin(ch[i].v), std::end(ch[i].v), v.begin());
            st.resetCh.emplace_back(int(i), v);
        }
        if (log) SDL_Log("band: p9 %s: %zu servo channels reset each frame", m.slot.c_str(), st.resetCh.size());
    }
    st.flags = (st.flags & ~kP9Modes) | kP9RealtimeIdle;
    // The look-ats start at 0 until a lookat_<m> key [I].
    p9Repick(m, true);
    if (const char* f = SDL_getenv("GD09_P9BANDLOG"); f && !p9Log_) {
        p9Log_ = std::make_shared<P9Log>();
        p9Log_->f = std::fopen(f, "w");
    }
}

void Band::p9PrePoll(Member& m) {
    auto it = p9m_.find(&m);
    if (it == p9m_.end()) return;
    // The blender adds into these after the servo posed (the rig's order):
    // the stroke added last frame is what was added on top of the value set
    // then; the servo poses bind + that stroke (one frame late) [I].
    auto& st = *it->second;
    auto& ch = m.character->bones().channels();
    if (st.lastSet.size() != st.resetCh.size()) st.lastSet.assign(st.resetCh.size(), {});
    for (size_t k = 0; k < st.resetCh.size(); ++k) {
        const auto& [i, bind] = st.resetCh[k];
        if (size_t(i) >= ch.size()) continue;
        float* v = ch[size_t(i)].v;
        std::array<float, 4> set;
        for (int j = 0; j < 4; ++j) set[size_t(j)] = bind[size_t(j)] + (st.primed ? v[j] - st.lastSet[k][size_t(j)] : 0.0f);
        if (ch[size_t(i)].type == scene::CharBonesSamples::kQuat) set = bind;  // rotations: the bind (the blend is not additive there) [I]
        std::copy(set.begin(), set.end(), v);
        st.lastSet[k] = set;
    }
    st.primed = true;
}

void Band::p9Poll(Member& m) {
    if (!p9m_.count(&m) || over_) return;
    p9Repick(m, false);
}

// ---- the face (r5 4.1) --------------------------------------------------------

void Band::p9SetupFace(Member& m) {
    static const bool legacy = envOn("GD09_P9FACE_LEGACY");
    if (legacy || !p9m_.count(&m)) return;
    auto& st = *p9m_[&m];
    chr::Character& c = *m.character;
    // The viseme set: the character's `viseme` CharClipSet (inline or its file).
    chr::ClipSet* set = nullptr;
    if (const scene::Directory* sub = c.proxyDir("viseme")) {
        p9Sets_.push_back(std::make_unique<chr::ClipSet>(const_cast<scene::Directory&>(*sub), m.miloPath + ":viseme"));
        set = p9Sets_.back().get();
    }
    if (!set || !set->clip("Base")) set = clips_->get("", "char/" + m.slot + "/viseme.milo");
    if (!set || !set->clip("Base")) {
        // The face clips in the character's own milo (Base, jaw_open ...).
        p9Sets_.push_back(std::make_unique<chr::ClipSet>(const_cast<scene::Directory&>(c.dir()), m.miloPath));
        set = p9Sets_.back().get();
    }
    if (!set->clip("Base")) {
        problems_.push_back(m.slot + ": no viseme Base");
        return;
    }
    // The driver's record (song.lipdrv) and the face servo (face.faceservo).
    const scene::CharLipSyncDriver* drv = nullptr;
    const scene::CharFaceServo* servo = nullptr;
    for (const auto& o : c.dir().objects) {
        if (!drv) drv = o->as<scene::CharLipSyncDriver>();
        if (!servo) servo = o->as<scene::CharFaceServo>();
    }
    if (drv) st.lipWeightOwner = drv->weightable.weightOwner;
    // The lip syncs: the song's <m>.lipsync, the blink track (char/gen/blinktrack).
    auto load = [&](const std::string& milo, const std::string& name) -> std::shared_ptr<const facefx::RbLipSync> {
        if (milo.empty() || !data_.exists(scene::miloArkPath(milo))) return nullptr;
        try {
            auto mi = scene::loadMilo(data_, scene::miloArkPath(milo));
            std::shared_ptr<const facefx::RbLipSync> found;
            mi->root().forEach([&](scene::Object& o) {
                if (!found && o.cls == "CharLipSync" && o.name == name) found = std::make_shared<facefx::RbLipSync>(facefx::RbLipSync::decode(o.record));
            });
            return found;
        } catch (const std::exception& e) {
            problems_.push_back(milo + ": " + e.what());
            return nullptr;
        }
    };
    st.lip = load(config_.p9SongMilo, m.slot + ".lipsync");
    static std::shared_ptr<const facefx::RbLipSync> blink;
    static bool blinkTried = false;
    if (!blinkTried) {
        blinkTried = true;
        for (const char* p : {"char/gen/blinktrack.milo", "char/blinktrack.milo"})
            if (!blink) blink = load(p, "blinktrack.lipsync");
        if (!blink)
            for (const char* p : {"char/gen/blinktrack.milo", "char/blinktrack.milo"})
                if (!blink) blink = load(p, "song.lipsync");
    }
    st.blink = blink;
    st.blinkOffset = faceRng_.real(0.0f, 1000.0f);
    // The names: the lip sync's, the blink track's, the face clips, the lids.
    auto addName = [&](const std::string& n) {
        auto it = std::find(st.names.begin(), st.names.end(), n);
        if (it != st.names.end()) return int(it - st.names.begin());
        st.names.push_back(n);
        return int(st.names.size() - 1);
    };
    for (const auto* l : {st.lip.get(), st.blink.get()})
        if (l)
            for (const std::string& n : l->names) addName(n);
    if (st.lip)
        for (const std::string& n : st.lip->names) st.lipIx.push_back(addName(n));
    if (st.blink)
        for (const std::string& n : st.blink->names) st.blinkIx.push_back(addName(n));
    st.blinkName = addName("Blink");
    st.lLids = addName(servo && !servo->blinkLeft.empty() ? servo->blinkLeft : std::string("l_lids"));
    st.rLids = addName(servo && !servo->blinkRight.empty() ? servo->blinkRight : std::string("r_lids"));
    for (const char* f : {"smile_01", "smile_02"}) addName(f);
    c.setRbFace(set, st.names);
    int mapped = 0;
    for (const std::string& n : st.names) mapped += set->clip(n) ? 1 : 0;
    if (log && st.blink) {
        std::string bn;
        for (const auto& n : st.blink->names) bn += " " + n;
        SDL_Log("band: p9 blink track names:%s", bn.c_str());
    }
    SDL_Log("band: p9 %s face %s: lip sync %s (%d frames), blink %s, %d of %zu names have a clip", m.slot.c_str(), set->path().c_str(), st.lip ? "yes" : "no",
            st.lip ? st.lip->frames : 0, st.blink ? "yes" : "no", mapped, st.names.size());
    Member* mm = &m;
    c.rbLipPoll = [this, mm](const chr::RigContext& ctx, facefx::FacePose& pose) {
        auto it = p9m_.find(mm);
        if (it == p9m_.end()) return false;
        P9Member& s = *it->second;
        std::vector<float> w(s.names.size(), 0.0f), smp;
        // 4.1 step 1: the driver's weight, less the override when it blends.
        float W = s.lipWeightOwner.empty() ? 1.0f : mm->character->rig().weightOf(s.lipWeightOwner);
        const int fc = s.faceClip.empty() ? -1 : int(std::find(s.names.begin(), s.names.end(), s.faceClip) - s.names.begin());
        if (fc >= 0 && size_t(fc) < s.names.size() && !s.faceAdd && s.faceWeight > 0) W *= 1 - std::min(1.0f, s.faceWeight);
        float blinkV = 0;
        bool songBlink = false;
        if (s.lip) {
            // Step 2-3: the song clock + 0.05 (minus WORLD_OFFSET_SEC), 30 fps.
            s.lip->sample(double(ctx.faceSongSeconds) + 0.05, false, smp);
            for (size_t i = 0; i < smp.size() && i < s.lipIx.size(); ++i) {
                const int k = s.lipIx[i];
                if (k == s.blinkName) blinkV = std::max(blinkV, smp[i]), songBlink = true;
                else w[size_t(k)] = std::max(w[size_t(k)], smp[i] * W);
            }
        }
        if (s.blink && !songBlink) {
            // play_blink: the blink track looped from a random offset.
            s.blink->sample(double(ctx.faceSongSeconds) + s.blinkOffset, true, smp);
            for (size_t i = 0; i < smp.size() && i < s.blinkIx.size(); ++i)
                if (s.blinkIx[i] == s.blinkName) blinkV = std::max(blinkV, smp[i]);
        }
        // Step 4: the override face clip.
        if (fc >= 0 && size_t(fc) < s.names.size() && s.faceWeight > 0) w[size_t(fc)] = std::max(w[size_t(fc)], std::min(1.0f, s.faceWeight));
        // Step 5: the blink onto the servo's lid clips [I: lid offset 0].
        w[size_t(s.blinkName)] = blinkV;
        w[size_t(s.lLids)] = std::max(w[size_t(s.lLids)], blinkV);
        w[size_t(s.rLids)] = std::max(w[size_t(s.rLids)], blinkV);
        s.lastW = w;
        pose.frames.clear();
        for (size_t i = 0; i < w.size(); ++i)
            if (w[i] > 0) pose.frames.push_back({int(i), std::min(w[i], 1.0f), int(i)});
        return true;
    };
}

// ---- dream_outfit (r5 5.2) ----------------------------------------------------

void Band::p9DreamOutfit(bool useDream, bool abbey) {
    // Step 3 [I: the port loads one outfit per song; the switch shows the
    // members in the outfit asked for when it is the one loaded, else keeps it].
    // Step 4: the amps and the mixer shown in abbeyroad.
    for (const char* n : {"george_amp", "john_amp", "paul_amp", "mixer"})
        if (scene::Object* o = world_.venue().find(n)) world_.setShowing(o, abbey);
    if (log) SDL_Log("band: p9 dream_outfit dream %d abbey %d (outfit %s)", int(useDream), int(abbey), useDream ? config_.p9DreamOutfit.c_str() : config_.p9HistOutfit.c_str());
}

// ---- measurements (GD09_P9BANDLOG=<file>) ------------------------------------

void Band::p9Measure() {
    FILE* f = p9Log_->f;
    if (!f) return;
    const double ms = song_ ? song_->tempo.tickToMs(beat_ * song_->tempo.division()) : seconds_ * 1000.0;
    for (auto& mp : members_) {
        Member& m = *mp;
        if (!m.character || !p9m_.count(&m)) continue;
        auto& st = *p9m_[&m];
        chr::Skeleton& sk = m.character->skeleton();
        // The pose change: mean degrees over the bones since the last frame.
        double sum = 0;
        int n = 0;
        st.lastRot.resize(size_t(sk.size()));
        for (int i = 0; i < sk.size(); ++i) {
            if (!startsWith(sk.name(i), "bone_")) continue;
            const auto& r = sk.local(i).rot;
            auto& p = st.lastRot[size_t(i)];
            float d = 0;
            for (int k = 0; k < 9; ++k) d += (r[size_t(k)] - p[size_t(k)]) * (r[size_t(k)] - p[size_t(k)]);
            sum += std::sqrt(d), ++n;
            std::copy(r.begin(), r.end(), p.begin());
        }
        const scene::CharClipSamples* cur = st.active ? st.active->firstPlaying() : nullptr;
        std::fprintf(f, "pose %.1f %s %.5f %s %s %#x\n", ms, m.slot.c_str(), n ? sum / n : 0.0, st.group.c_str(), cur ? cur->name.c_str() : "-", st.flags);
        if (m.slot == "ringo") {
            scene::Xfm l, r;
            const bool hl = m.character->worldOf("bone_L-hand.mesh", l), hr = m.character->worldOf("bone_R-hand.mesh", r);
            if (hl || hr) std::fprintf(f, "tips %.1f %.3f %.3f %.3f %.3f %.3f %.3f\n", ms, l.pos[0], l.pos[1], l.pos[2], r.pos[0], r.pos[1], r.pos[2]);
            for (const char* bn : {"bone_L-hand.mesh", "bone_L-stick.mesh", "bone_pelvis.mesh", "bone_drumbase.mesh", "bone_head.mesh"}) {
                scene::Xfm x;
                if (m.character->worldOf(bn, x)) std::fprintf(f, "bone %.1f %s %.2f %.2f %.2f\n", ms, bn, x.pos[0], x.pos[1], x.pos[2]);
            }
            {
                chr::Skeleton& sk2 = m.character->skeleton();
                for (const char* bn : {"bone_L-tip.mesh", "bone_L-tip_snare.mesh", "bone_L-tip_hihat.mesh", "bone_target_snare.mesh"}) {
                    const int i = sk2.find(bn);
                    if (i >= 0) std::fprintf(f, "loc %.1f %s parent %s %.2f %.2f %.2f\n", ms, bn, sk2.parent(i) >= 0 ? sk2.name(sk2.parent(i)).c_str() : "-", sk2.local(i).pos[0], sk2.local(i).pos[1], sk2.local(i).pos[2]);
                }
            }
            std::fprintf(f, "w %.1f ringo", ms);
            for (const char* n : {"main.drv", "main_add.drv", "main_play.weight", "left_hand.dmidi", "right_hand.dmidi", "left_hand.weight", "right_hand.weight", "left_hand_ik.weight", "right_hand_ik.weight", "left_hand.ikhand", "right_hand.ikhand"})
                std::fprintf(f, " %s=%.2f", n, m.character->rig().weightOf(n));
            if (chr::ClipDriver* d = m.character->driver("main_add.drv")) std::fprintf(f, " add=%s", d->firstPlaying() ? d->firstPlaying()->name.c_str() : "-");
            if (chr::ClipDriver* d = m.character->driver("right_hand.dmidi")) std::fprintf(f, " rh=%s", d->firstPlaying() ? d->firstPlaying()->name.c_str() : "-");
            std::fprintf(f, "\n");
        }
        if (!st.lastW.empty()) {
            std::fprintf(f, "vis %.1f %s", ms, m.slot.c_str());
            for (size_t i = 0; i < st.lastW.size(); ++i)
                if (st.lastW[i] > 0.01f) std::fprintf(f, " %s=%.2f", st.names[i].c_str(), st.lastW[i]);
            std::fprintf(f, "\n");
        }
    }
}
