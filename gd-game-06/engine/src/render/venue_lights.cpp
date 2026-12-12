// SPDX-License-Identifier: LicenseRef-GDE-PolyForm-NC-1.0.0-plus-terms
// Guitar Dream Engine, https://github.com/mbracali/prj-gd-engine. See LICENSE and LICENSE-ADDITIONAL-TERMS.md.
#include "render/venue_lights.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>

#include <SDL3/SDL_log.h>
#include <SDL3/SDL_stdinc.h>

#include "data/qbkey.h"
#include "script/globals.h"

namespace venue {
namespace {

constexpr uint32_t K(const char* s) { return qbkey::key(s); }

const qb::Struct* structOf(const qb::Value* v) { return v && v->type == qb::Type::Struct ? v->st.get() : nullptr; }
uint32_t keyOf(const qb::Value* v) { return v && (v->type == qb::Type::Key || v->type == qb::Type::KeyPtr) ? v->key : 0; }
float num(const qb::Value* v, float f) { return v && (v->type == qb::Type::Float || v->type == qb::Type::Int) ? v->number() : f; }
bool hasFlag(const qb::Struct* st, uint32_t flag) {
    if (!st) return false;
    for (const qb::Item& it : st->items)
        if (it.name == 0 && it.value.type == qb::Type::Key && it.value.key == flag) return true;
    return false;
}
const char* perfName(Performance p) { return p == Performance::Poor ? "poor" : p == Performance::Good ? "good" : "medium"; }

}  // namespace

void LightShow::init(const Venue& v, const Globals& g, const Chart& chart, size_t counter) {
    v_ = &v, g_ = &g;
    counter_ = counter;
    pending_.clear();  // [I: the original keeps them across songs, like the counter; per song here, like R and L]
    script_ = Script::None;
    notes_ = chart.lightshow;
    std::stable_sort(notes_.begin(), notes_.end(), [](const ChartEvent& a, const ChartEvent& b) { return a.time < b.time; });
    offsetMs_ = qbNumber(g, K("lightshow_offset_ms"), 100);
    defaultBlend_ = blend_ = qbNumber(g, K("lightshow_defaultblendtime"), 0.15f);
    overrideMix_ = qbNumber(g, K("lightshow_coloroverrideblend"), 0.4f);
    if (const qb::Value* ex = g.find(K("LightShow_ColorOverrideExcludeLights")); ex && ex->type == qb::Type::Array && ex->arr)
        for (const qb::Value& k : ex->arr->values) overrideExclude_.insert(k.key);
    mapping_ = structOf(v.find(v.key("_lightshow_mapping")));
    snapshots_ = structOf(v.find(v.key("_snapshots")));
    lights_.resize(v.lights.size());
    lightIndex_.clear();
    for (size_t i = 0; i < v.lights.size(); ++i) lightIndex_.emplace(v.lights[i].name, i);
    for (size_t i = 0; i < v.lights.size(); ++i) {
        const Light& l = v.lights[i];
        LightState s{l.color, l.intensity, l.attenStart, l.attenEnd, l.specular, l.shadow};
        lights_[i].from = lights_[i].to = s;
    }
    // The light housings: game objects with a lightvolumetype [C data: the _gfx node arrays].
    housings_.clear();
    for (const Node& n : v.nodes) {
        if (!n.st || !n.st->find(K("lightvolumetype"))) continue;
        HousingState h;
        h.pos = n.pos, h.rot = n.rot;
        auto rgb = [&](uint32_t key, Vec3 fallback) {
            const qb::Value* c = n.st->find(key);
            if (!c || c->type != qb::Type::Array || !c->arr || c->arr->values.size() < 3) return fallback;
            return Vec3{c->arr->values[0].number() / 255.0f, c->arr->values[1].number() / 255.0f, c->arr->values[2].number() / 255.0f};
        };
        h.volumeColor = rgb(K("volumecolor"), {1, 1, 1});
        h.projectorColor = rgb(K("projectorcolor"), {0, 0, 0});
        h.startRadius = num(n.st->find(K("startradius")), 0), h.endRadius = num(n.st->find(K("endradius")), 0);
        h.innerRadius = num(n.st->find(K("innerradius")), 0), h.range = num(n.st->find(K("range")), 0);
        h.density = num(n.st->find(K("volumedensity")), 0);
        HousingTarget& ht = housings_[n.name] = HousingTarget{h, h, 0, 0};
        ht.posFrom = ht.posTo = h.pos, ht.rotFrom = ht.rotTo = h.rot;
        ht.followPos = h.pos;
        ht.follow = keyOf(n.st->find(K("followtarget")));
        if (ht.follow == K("none")) ht.follow = 0;
        const uint32_t pt = keyOf(n.st->find(K("projectortype")));
        ht.projector = pt && pt != K("none");
        for (const qb::Item& it : n.st->items)  // the bare flag $ignoresnapshotpositions
            if (it.name == 0 && it.value.type == qb::Type::Key && it.value.key == K("ignoresnapshotpositions")) ht.ignorePositions = true;
    }
    // lightvolume_follow (global): the follow housings' allowedradius signal
    // and driftlerpmap [(out0, out1), (in0, in1)] (research r9 Q2).
    follow_.clear();
    followMs_ = -1e18;
    if (const qb::Struct* lf = structOf(g.find(K("lightvolume_follow")))) {
        if (const qb::Struct* ar = structOf(lf->find(K("allowedradius")))) {
            followAmp_ = num(ar->find(K("amplitude")), followAmp_);
            followCenter_ = num(ar->find(K("center")), followCenter_);
            followPeriod_ = num(ar->find(K("periodbase")), followPeriod_);
            if (const qb::Value* m = ar->find(K("multiples")); m && m->type == qb::Type::Array && m->arr && !m->arr->values.empty()) {
                followMultiples_.clear();
                for (const qb::Value& x : m->arr->values) followMultiples_.push_back(x.number());
            }
        }
        if (const qb::Value* dm = lf->find(K("driftlerpmap")); dm && dm->type == qb::Type::Array && dm->arr && dm->arr->values.size() >= 2) {
            const qb::Value &o = dm->arr->values[0], &in = dm->arr->values[1];
            if (o.type == qb::Type::Pair && in.type == qb::Type::Pair)
                driftOut0_ = o.f[0], driftOut1_ = o.f[1], driftIn0_ = in.f[0], driftIn1_ = in.f[1];
        }
    }
    if (SDL_getenv("GD06_FOLLOW_LOG"))
        SDL_Log("lightshow: follow radius %.3f + %.3f, period %.4f, %zu multiples; drift %.2f..%.2f -> %.2f..%.2f", followCenter_, followAmp_,
                followPeriod_, followMultiples_.size(), driftIn0_, driftIn1_, driftOut0_, driftOut1_);
    // Progression_SetProgressionNodeFlags outside an encore / the 3.5 tier
    // change: LS_ALWAYS, LS_3_5_PRE and LS_ENCORE_PRE on [C scripts; I: the
    // quickplay values]; LightShow_InitEventMappings: LS_SPOTLIGHT_GUITARIST on.
    for (const char* f : {"LS_ALWAYS", "LS_3_5_PRE", "LS_ENCORE_PRE", "LS_SPOTLIGHT_GUITARIST"}) flags_.insert(K(f));
    // LightShow_InitEventMappings: LightShow_SetParams performance=medium mood=intro [C].
    perf_ = Performance::Medium;
    mood_ = K("intro");
    setStateFlags();
    enterProcessor(-1e9);
}

const qb::Value* LightShow::modeEntry() const {
    if (!mapping_) return nullptr;
    const qb::Struct* mood = structOf(mapping_->find(mood_));
    if (!mood) return nullptr;
    if (const qb::Value* e = mood->find(K(perfName(perf_)))) return e;
    return mood->find(K("default"));
}

void LightShow::setStateFlags() {
    // lightshow_statenodeflagmapping: the performance's flags, then the mood's [C].
    const qb::Value* m = g_->find(K("LightShow_StateNodeFlags"));
    if (m && m->type == qb::Type::Array && m->arr)
        for (const qb::Value& f : m->arr->values) flags_.erase(f.key);
    const qb::Value* map = g_->find(K("lightshow_statenodeflagmapping"));
    const qb::Struct* ms = structOf(map);
    if (!ms) return;
    auto apply = [&](const qb::Struct* group, uint32_t key) {
        if (!group) return;
        const qb::Value* list = group->find(key);
        if (!list || list->type != qb::Type::Array || !list->arr) return;
        for (const qb::Value& pair : list->arr->values) {
            const qb::Struct* p = structOf(&pair);
            if (!p || p->items.size() < 2) continue;
            const uint32_t flag = p->items[0].value.key;
            if (p->items[1].value.number() != 0) flags_.insert(flag);
            else flags_.erase(flag);
        }
    };
    apply(structOf(ms->find(K("performance"))), K(perfName(perf_)));
    apply(structOf(ms->find(K("mood"))), mood_);
}

float LightShow::progress(double start, double blend, uint32_t motion, double ms) {
    // stage.md R2-2: t = e / d, e = elapsed whole ms since the play, d =
    // trunc(blend time x 1000) ms; t = 1 when e > d or d = 0; f the morph
    // curve (smooth 3t^2 - 2t^3 unless the entry names another motion).
    // UNKNOWN (open): which whole-ms clock and its phase; taken as the
    // frame's song time truncated to ms, which fits both lab samples.
    const double d = std::trunc(double(float(blend) * 1000.0f));
    if (d <= 0) return 1.0f;
    const double e = std::floor(ms) - std::floor(start);
    if (e >= d) return 1.0f;
    if (e <= 0) return 0.0f;
    const float u = float(e / d);
    if (motion == K("ease_in")) return u * u;
    if (motion == K("ease_out")) return 2 * u - u * u;
    if (motion == K("linear")) return u;
    return u * u * (3 - 2 * u);
}

LightState LightShow::at(size_t i, double t) const {
    const Target& tg = lights_[i];
    const float s = progress(tg.start, tg.blend, tg.motion, t);
    if (s >= 1.0f) return tg.to;
    LightState r;
    for (size_t k = 0; k < 3; ++k) r.color[k] = tg.from.color[k] + (tg.to.color[k] - tg.from.color[k]) * s;
    r.intensity = tg.from.intensity + (tg.to.intensity - tg.from.intensity) * s;
    r.attenStart = tg.from.attenStart + (tg.to.attenStart - tg.from.attenStart) * s;
    r.attenEnd = tg.from.attenEnd + (tg.to.attenEnd - tg.from.attenEnd) * s;
    r.specular = tg.from.specular + (tg.to.specular - tg.from.specular) * s;
    r.shadow = tg.from.shadow + (tg.to.shadow - tg.from.shadow) * s;
    return r;
}

std::vector<size_t> LightShow::snapshotLights(uint32_t snapshot, size_t n) const {
    std::vector<size_t> out;
    const qb::Value* list = snapshots_ ? snapshots_->find(snapshot) : nullptr;
    if (!list || list->type != qb::Type::Array || !list->arr || !v_) return out;
    for (const qb::Value& ev : list->arr->values) {
        if (out.size() >= n) break;
        const qb::Struct* e = structOf(&ev);
        const uint32_t light = e ? keyOf(e->find(K("lightchecksum"))) : 0;
        if (!light) continue;
        for (size_t i = 0; i < v_->lights.size(); ++i)
            if (v_->lights[i].name == light) {
                out.push_back(i);
                break;
            }
    }
    return out;
}

Vec3 LightShow::tint(const Vec3& sc) const {
    // c + w (o - c), scaled to |c| (r, g, b), each channel clamped to [0, 1].
    Vec3 c;
    for (size_t k = 0; k < 3; ++k) c[k] = sc[k] + overrideMix_ * (overrideColor_[k] - sc[k]);
    const float ls = std::sqrt(sc[0] * sc[0] + sc[1] * sc[1] + sc[2] * sc[2]);
    const float lc = std::sqrt(c[0] * c[0] + c[1] * c[1] + c[2] * c[2]);
    if (lc > 0)
        for (size_t k = 0; k < 3; ++k) c[k] *= ls / lc;
    for (size_t k = 0; k < 3; ++k) c[k] = std::clamp(c[k], 0.0f, 1.0f);
    return c;
}

void LightShow::play(uint32_t snapshot, double t, bool positions) {
    // LightShow_PlaySnapshot: each entry sets one light (lightchecksum) to
    // light_setparams (821B4950): r g b / 255, intensity, specularintensity,
    // shadowintensity; FarAttenStart / End are not applied (the scripts'
    // ApplyLightFarAtten*Change are empty) [C]; blended over the current time
    // (LightShow_SetTime; 0 while disabled) [I: the blend].
    if (!snapshots_) return;
    const qb::Value* list = snapshots_->find(snapshot);
    if (!list || list->type != qb::Type::Array || !list->arr) return;
    snapshot_ = snapshot;
    ++changes_;
    static const bool logPlays = SDL_getenv("GD06_LIGHTOBJ_LOG") != nullptr;
    if (logPlays)
        SDL_Log("lightshow: %.0f ms play %s (%zu entries)%s%s", t, qbkey::names().get(snapshot).c_str(), list->arr->values.size(),
                positions ? " positions" : "", override_ ? " override" : "");
    for (const qb::Value& ev : list->arr->values) {
        const qb::Struct* e = structOf(&ev);
        if (!e) continue;
        // A housing entry (research r9 Q1): the seven light-volume fields
        // always (a missing key keeps the current value), both colours
        // tinted by the colour override; pos / Quat only when played with
        // positions, the housing has neither $ignoresnapshotpositions nor a
        // followtarget, and the light stays on. Each blends from its current
        // value over the show's blend time (smoothstep).
        if (const uint32_t hs = keyOf(e->find(K("housingchecksum")))) {
            auto it = housings_.find(hs);
            if (it == housings_.end()) continue;
            HousingTarget& h = it->second;
            const HousingState cur = housingAt(h, t);
            h.from = cur;
            h.to = cur;
            h.to.startRadius = num(e->find(K("startradius")), cur.startRadius);
            h.to.endRadius = num(e->find(K("endradius")), cur.endRadius);
            h.to.innerRadius = num(e->find(K("innerradius")), cur.innerRadius);
            h.to.range = num(e->find(K("range")), cur.range);
            h.to.density = num(e->find(K("volumedensity")), cur.density);
            auto colour = [&](const char* arr, const char* r, const char* g, const char* b, const Vec3& c) {
                if (const qb::Value* a = e->find(K(arr)); a && a->type == qb::Type::Array && a->arr && a->arr->values.size() >= 3)
                    return Vec3{a->arr->values[0].number() / 255.0f, a->arr->values[1].number() / 255.0f, a->arr->values[2].number() / 255.0f};
                return Vec3{num(e->find(K(r)), c[0] * 255) / 255.0f, num(e->find(K(g)), c[1] * 255) / 255.0f, num(e->find(K(b)), c[2] * 255) / 255.0f};
            };
            h.to.volumeColor = colour("volumecolor", "volumecolorred", "volumecolorgreen", "volumecolorblue", cur.volumeColor);
            h.to.projectorColor = colour("projectorcolor", "projectorcolorred", "projectorcolorgreen", "projectorcolorblue", cur.projectorColor);
            const bool entryColours = e->find(K("volumecolor")) || e->find(K("volumecolorred")) || e->find(K("projectorcolor")) ||
                                      e->find(K("projectorcolorred"));
            if (entryColours && override_ && perf_ != Performance::Poor && !overrideExclude_.count(hs)) {
                h.to.volumeColor = tint(h.to.volumeColor);
                h.to.projectorColor = tint(h.to.projectorColor);
            }
            h.start = t;
            h.blend = timeEnabled_ ? blend_ : num(e->find(K("time")), 0.0f);
            h.motion = timeEnabled_ ? 0 : keyOf(e->find(K("motion")));
            const Vec3 pc = h.to.projectorColor;
            const bool on = h.to.density > 0 || (h.projector && (pc[0] > 0 || pc[1] > 0 || pc[2] > 0));
            if (positions && !h.ignorePositions && !h.follow && on) {
                const qb::Value* p = e->find(K("pos"));
                const qb::Value* q = e->find(K("Quat"));
                if ((p && p->type == qb::Type::Vector) || (q && q->type == qb::Type::Vector)) {
                    h.posFrom = cur.pos, h.rotFrom = cur.rot;
                    if (p && p->type == qb::Type::Vector) h.posTo = {p->f[0], p->f[1], p->f[2]};
                    else h.posTo = cur.pos;
                    if (q && q->type == qb::Type::Vector) {
                        const float w2 = 1.0f - q->f[0] * q->f[0] - q->f[1] * q->f[1] - q->f[2] * q->f[2];
                        h.rotTo = {q->f[0], q->f[1], q->f[2], std::sqrt(std::max(0.0f, w2))};
                    } else h.rotTo = cur.rot;
                    h.posStart = t, h.posBlend = h.blend, h.posMotion = h.motion;
                }
            }
            continue;
        }
        const uint32_t light = keyOf(e->find(K("lightchecksum")));
        if (!light) continue;
        for (size_t i = 0; i < v_->lights.size(); ++i) {
            if (v_->lights[i].name != light) continue;
            Target& tg = lights_[i];
            tg.from = at(i, t);
            tg.to.color = {num(e->find(K("r")), tg.to.color[0] * 255) / 255.0f, num(e->find(K("g")), tg.to.color[1] * 255) / 255.0f,
                           num(e->find(K("b")), tg.to.color[2] * 255) / 255.0f};
            tg.to.intensity = num(e->find(K("intensity")), tg.to.intensity);
            tg.to.specular = num(e->find(K("specularintensity")), tg.to.specular);
            tg.to.shadow = num(e->find(K("shadowintensity")), tg.to.shadow);
            if (strobeOn_ && mood_ == K("strobe")) tg.to.intensity = 1.0f;  // LightShow_AppendSnapshotParams intensity=1.0
            // The colour override (stage.md R2-3), at the play, unless the
            // light is excluded or the performance is poor: c = s + w (o - s),
            // scaled to |s| (r, g, b), each channel clamped to [0, 1].
            if (override_ && perf_ != Performance::Poor && !overrideExclude_.count(light)) tg.to.color = tint(tg.to.color);
            tg.start = t, tg.playedAt = t;
            // Blend time disabled (strobe): the entry's own time (default 0) and motion (R2-2).
            tg.blend = timeEnabled_ ? blend_ : num(e->find(K("time")), 0.0f);
            tg.motion = timeEnabled_ ? 0 : keyOf(e->find(K("motion")));
        }
    }
}

void LightShow::cycle(double t, bool positions) {
    // "Next snapshot" of the mood's list for the performance (stage.md 3.2):
    // k = counter mod n; with positions: past the remembered snapshot (n > 1),
    // then past the last played (n > 2); entry k plays, becomes the last
    // played (and, with positions, the remembered one: blackout and flare's
    // enter too); k + 1. No random draw [M lab r6: 96 cycles, 0-46 s].
    const qb::Struct* e = structOf(modeEntry());
    if (!e) return;
    const qb::Value* list = e->find(K("snapshots"));
    if (list && list->type == qb::Type::KeyPtr) list = v_->find(list->key);
    if (!list || list->type != qb::Type::Array || !list->arr || list->arr->values.empty()) return;
    const auto& vals = list->arr->values;
    const size_t n = vals.size();
    size_t k = counter_ % n;
    if (positions) {
        if (n > 1 && vals[k].key == savedSnapshot_) k = (k + 1) % n;
        if (n > 2 && vals[k].key == snapshot_) k = (k + 1) % n;
    }
    play(vals[k].key, t, positions);
    if (positions) savedSnapshot_ = vals[k].key;
    counter_ = k + 1;
}

void LightShow::setParams(uint32_t mood, Performance perf, double t) {
    // LightShow_SetParams (stage.md R2-4): only on a change; the node flags
    // recomputed; the processor of the new (mood, performance) re-entered
    // (exit, then enter) only if it differs from the current one. The
    // venue's transition scripts are not run here.
    if (mood == mood_ && perf == perf_) return;
    mood_ = mood, perf_ = perf;
    setStateFlags();
    const qb::Struct* e = structOf(modeEntry());
    const uint32_t proc = e ? keyOf(e->find(K("processor"))) : 0;
    if (proc == processor_) return;
    enterProcessor(t);
}

void LightShow::enterProcessor(double t) {
    // The old processor's exit script.
    if (processor_ == K("Strobe_Generic")) timeEnabled_ = true;  // LightShow_Strobe_Exit: SetTime enable
    const qb::Struct* e = structOf(modeEntry());
    processor_ = e ? keyOf(e->find(K("processor"))) : 0;
    strobeOn_ = false;
    if (processor_ == K("Strobe_Generic")) {
        // Strobe_Generic's enter: the blend time disabled; the strobetoggles
        // alternate from the snapshot showing now (stage.md 3.2).
        timeEnabled_ = false;
        strobeBase_ = snapshot_;
        strobeAway_ = false;
    } else if (processor_) {
        // LightShow_GenericMood_Enter / LightShow_Poor_Enter / blackout / flare: positions yes.
        cycle(t, true);
    }
    // The old processor's event script is killed (its pending event kept);
    // the new one's starts on the next frame (research r6 3.3).
    script_ = processor_ && processor_ != K("Blackout_Generic") && processor_ != K("Flare_Generic") && processor_ != K("Strobe_Generic")
                  ? Script::Starting
                  : Script::None;
}

bool LightShow::cyclesOnEvents() const {
    // GenericMood_Event cycles on a snapshotchange; Poor_Event waits but never cycles [C].
    return processor_ && processor_ != K("Poor_Generic") && processor_ != K("Blackout_Generic") && processor_ != K("Flare_Generic") &&
           processor_ != K("Strobe_Generic");
}

void LightShow::runScript(double t) {
    if (script_ == Script::None) return;
    script_ = Script::Waiting;  // a starting script's first wait, or a waiting one's next
    auto it = pending_.find(processor_);
    if (it == pending_.end() || !it->second.set) return;
    const bool positions = it->second.positions;
    it->second.set = false;
    if (cyclesOnEvents()) cycle(t, positions);
}

void LightShow::applyNote(const ChartEvent& e, double t) {
    // LightShow_NoteMapping [C]: 70..76 moods, 61..69 colour overrides,
    // 60 strobe toggle, 57 / 58 snapshot change, 56 pyro, 39..53 blend time.
    const qb::Value* map = g_->find(K("LightShow_NoteMapping"));
    if (!map || map->type != qb::Type::Array || !map->arr) return;
    for (const qb::Value& m : map->arr->values) {
        const qb::Struct* st = structOf(&m);
        if (!st || int(num(st->find(K("midinote")), -1)) != e.note) continue;
        const qb::Struct* params = structOf(st->find(K("params")));
        const uint32_t scr = keyOf(st->find(K("scr"))), event = keyOf(st->find(K("event")));
        if (scr == K("LightShow_SetParams")) {
            const uint32_t mood = params ? keyOf(params->find(K("mood"))) : 0;
            if (mood) setParams(mood, perf_, t);
        } else if (scr == K("LightShow_OverrideColor")) {
            override_ = !hasFlag(params, K("OFF"));
            if (override_) {
                const uint32_t c = params ? keyOf(params->find(K("color"))) : 0;
                const qb::Struct* table = structOf(g_->find(K("lightshow_coloroverrides")));
                const qb::Value* col = table ? table->find(c) : nullptr;
                if (col && col->type == qb::Type::Vector) overrideColor_ = {col->f[0] / 255, col->f[1] / 255, col->f[2] / 255};
                else override_ = false;
            }
        } else if (scr == K("LightShow_SetTime")) {
            if (hasFlag(params, K("default"))) blend_ = defaultBlend_;
            else if (params) blend_ = num(params->find(K("time")), float(defaultBlend_));
        } else if (event == K("snapshotchange")) {
            // positions from the note: 58 usesnapshotpositions = true, 57 false (stage.md 3.1).
            // Sent to the current processor: kept in its pending slot when its
            // event script is waiting (consumed the next frame, or, if the
            // processor exits first, when it is entered again), dropped when
            // it is not (the frame of its enter; blackout, flare) [M lab r6 3.3].
            const bool positions = !params || keyOf(params->find(K("usesnapshotpositions"))) != K("false");
            if (script_ == Script::Waiting) pending_[processor_] = Pending{true, positions};
        } else if (event == K("strobetoggle")) {
            if (processor_ == K("Strobe_Generic")) {
                // Alternates: the next snapshot (positions no, not remembered),
                // then back to the one showing when the strobe started at intensity 1.0 (stage.md 3.2).
                // strobeAway_: showing the next snapshot; strobeOn_ (read by
                // play()) only while the base plays again at intensity 1.0.
                strobeAway_ = !strobeAway_;
                if (strobeAway_) cycle(t, false);
                else if (strobeBase_) {
                    strobeOn_ = true;
                    play(strobeBase_, t, false);
                    strobeOn_ = false;
                }
            }
        }
        return;
    }
}

void LightShow::update(double ms, const PerfTimeline& perf) {
    // One game frame at song time `ms`. The rock meter's changes come first
    // (the gem and input iterators run before the light-show iterator,
    // stage.md 2.1, R2-4), then the light-show iterator: a note is due when
    // song time + gem_offset + lightshow_offset_ms >= its time, handled on
    // that frame, at the frame's song time (the blend starts there).
    // gem_offset is the gem scroller's (-66 on the 360). Called once per game frame.
    // Open: the lab's MaxsKC M4 fits a note check one frame later (the
    // previous frame's song time), its M1 and every other blend this frame's;
    // this frame's is kept (lights 98 against 97 of 104).
    const double check = ms;
    now_ = std::max(now_, ms);
    if (followMs_ > -1e17 && ms > followMs_) stepFollow(ms - followMs_);
    followMs_ = std::max(followMs_, ms);
    runScript(now_);
    while (perfAt_ < perf.changes.size() && perf.changes[perfAt_].first <= ms) setParams(mood_, perf.changes[perfAt_++].second, now_);
    while (noteAt_ < notes_.size() && double(notes_[noteAt_].time) - (offsetMs_ + gemOffsetMs_) <= check) applyNote(notes_[noteAt_++], now_);
}

HousingState LightShow::housingAt(const HousingTarget& h, double t) const {
    // The volume block and the position morph, each on its own blend (research r9 1.2, 1.4).
    const float s = progress(h.start, h.blend, h.motion, t);
    auto mixf = [](float a, float b, float f) { return a + (b - a) * f; };
    HousingState r = h.to;
    if (s < 1.0f) {
        for (size_t k = 0; k < 3; ++k) {
            r.volumeColor[k] = mixf(h.from.volumeColor[k], h.to.volumeColor[k], s);
            r.projectorColor[k] = mixf(h.from.projectorColor[k], h.to.projectorColor[k], s);
        }
        r.startRadius = mixf(h.from.startRadius, h.to.startRadius, s), r.endRadius = mixf(h.from.endRadius, h.to.endRadius, s);
        r.innerRadius = mixf(h.from.innerRadius, h.to.innerRadius, s), r.range = mixf(h.from.range, h.to.range, s);
        r.density = mixf(h.from.density, h.to.density, s);
    }
    const float m = progress(h.posStart, h.posBlend, h.posMotion, t);
    if (m >= 1.0f) {
        r.pos = h.posTo, r.rot = h.rotTo;
        return r;
    }
    for (size_t k = 0; k < 3; ++k) r.pos[k] = mixf(h.posFrom[k], h.posTo[k], m);
    // nlerp of the rotation (shortest way) [I].
    Quat a = h.rotFrom, b = h.rotTo;
    const float d = a[0] * b[0] + a[1] * b[1] + a[2] * b[2] + a[3] * b[3];
    if (d < 0) b = {-b[0], -b[1], -b[2], -b[3]};
    float len = 0;
    for (size_t k = 0; k < 4; ++k) r.rot[k] = mixf(a[k], b[k], m), len += r.rot[k] * r.rot[k];
    len = std::sqrt(std::max(len, 1e-12f));
    for (float& c : r.rot) c /= len;
    return r;
}

void LightShow::stepFollow(double dtMs) {
    // research r9 Q2: per game frame, the housing's x / z close on the
    // target's pelvis: no move inside 0.2 R (R the allowedradius signal,
    // its phase stepped first), up to 40 % of the gap from 0.7 R.
    static const bool log = SDL_getenv("GD06_FOLLOW_LOG") != nullptr;
    for (auto& [name, h] : housings_) {
        if (!h.follow) continue;
        h.phase += float(dtMs / 1000.0 * 60.0 * double(followPeriod_) * M_PI);
        h.phase = std::fmod(h.phase, float(2 * M_PI));
        auto f = follow_.find(h.follow);
        if (f == follow_.end()) continue;
        const Vec3& T = f->second;
        const float dx = T[0] - h.followPos[0], dz = T[2] - h.followPos[2];
        const float d = std::sqrt(dx * dx + dz * dz);
        if (d < 1e-6f) continue;
        float sig = 0;
        for (float mlt : followMultiples_) sig += std::sin(h.phase * mlt) / mlt;
        const float R = followCenter_ + followAmp_ * sig;
        const float u = std::clamp((d / std::max(R, 1e-6f) - driftIn0_) / std::max(driftIn1_ - driftIn0_, 1e-6f), 0.0f, 1.0f);
        const float k = driftOut0_ + (driftOut1_ - driftOut0_) * u;
        h.followPos[0] += k * dx, h.followPos[2] += k * dz;
        if (log && k > 0)
            SDL_Log("follow %.0f %s: pelvis (%.3f %.3f) R %.3f d %.3f k %.3f -> (%.3f %.3f)", followMs_, qbkey::names().get(name).c_str(), T[0], T[2], R,
                    d, k, h.followPos[0], h.followPos[2]);
    }
}

bool LightShow::housing(uint32_t node, double ms, HousingState& out) const {
    auto it = housings_.find(node);
    if (it == housings_.end()) return false;
    out = housingAt(it->second, ms);
    // followtarget: its chased x / z (stepFollow), its own height (research r9 Q2).
    if (it->second.follow) out.pos[0] = it->second.followPos[0], out.pos[2] = it->second.followPos[2];
    return true;
}

bool LightShow::lightOn(const Light& l) const {
    int enabled = -1;
    if (!scriptLights_.empty())
        if (const size_t* i = lightOf(l.name))
            if (auto it = scriptLights_.find(*i); it != scriptLights_.end()) enabled = it->second.enabled;
    if (enabled == 0) return false;
    if (enabled < 0 && !l.createdAtStart && !(l.createdOn && flag(l.createdOn))) return false;
    return groupsOff_.empty() || !groupsOff_.count(l.group ? l.group : K("defaultgroup"));
}

bool LightShow::setLightEnabled(uint32_t name, bool on) {
    const size_t* i = lightOf(name);
    if (!i) return false;
    scriptLights_[*i].enabled = on ? 1 : 0;
    return true;
}

bool LightShow::setLightIntensity(uint32_t name, float intensity, double t) {
    const size_t* i = lightOf(name);
    if (!i) return false;
    ScriptLight& s = scriptLights_[*i];
    s.hasIntensity = true, s.intensity = intensity, s.intensityAt = t;
    return true;
}

bool LightShow::setLightColor(uint32_t name, const Vec3& color, double t) {
    const size_t* i = lightOf(name);
    if (!i) return false;
    ScriptLight& s = scriptLights_[*i];
    s.hasColor = true, s.color = color, s.colorAt = t;
    return true;
}

bool LightShow::lightIntensity(uint32_t name, double t, float& out) const {
    const size_t* i = lightOf(name);
    if (!i || *i >= lights_.size()) return false;
    out = at(*i, t).intensity;
    if (auto it = scriptLights_.find(*i); it != scriptLights_.end() && it->second.hasIntensity && it->second.intensityAt >= lights_[*i].playedAt)
        out = it->second.intensity;
    return true;
}

void LightShow::pushWorldLights() { pushed_.push_back(scriptLights_); }

void LightShow::popWorldLights() {
    if (pushed_.empty()) return;
    scriptLights_ = std::move(pushed_.back());
    pushed_.pop_back();
}

void LightShow::evaluate(double ms, std::vector<LightState>& out) const {
    out.resize(lights_.size());
    for (size_t i = 0; i < lights_.size(); ++i) {
        out[i] = at(i, ms);  // the colour override is in the targets (play, R2-3)
    }
    // The scripts' set values, until a later snapshot entry of the light.
    for (const auto& [i, s] : scriptLights_) {
        if (i >= out.size()) continue;
        if (s.hasIntensity && s.intensityAt >= lights_[i].playedAt) out[i].intensity = s.intensity;
        if (s.hasColor && s.colorAt >= lights_[i].playedAt) out[i].color = s.color;
    }
}

}  // namespace venue
