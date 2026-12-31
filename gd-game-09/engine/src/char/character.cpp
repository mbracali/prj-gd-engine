// SPDX-License-Identifier: LicenseRef-GDE-PolyForm-NC-1.0.0-plus-terms
// Guitar Dream Engine, https://github.com/mbracali/prj-gd-engine. See LICENSE and LICENSE-ADDITIONAL-TERMS.md.
#include "char/character.h"

#include <map>

#include <SDL3/SDL.h>

#include <algorithm>
#include <cmath>
#include <functional>
#include <stdexcept>

#include "data/game_data.h"
#include "render/scene_gpu.h"
#include "scene/anim.h"

namespace chr {

namespace {

bool startsWith(const std::string& s, const char* p) { return s.rfind(p, 0) == 0; }

// 0x821A50E8 / 0x8217B1C0 / 0x8214C240: a rotation about one axis.
std::array<float, 9> axisRot(int axis, float a) {
    const float c = std::cos(a), s = std::sin(a);
    switch (axis) {
    case 0: return {1, 0, 0, 0, c, s, 0, -s, c};
    case 1: return {c, 0, -s, 0, 1, 0, s, 0, c};
    default: return {c, s, 0, -s, c, 0, 0, 0, 1};
    }
}

std::array<float, 9> mul3(const std::array<float, 9>& a, const std::array<float, 9>& b) {
    std::array<float, 9> r{};
    for (int i = 0; i < 3; ++i)
        for (int j = 0; j < 3; ++j) {
            float s = 0;
            for (int k = 0; k < 3; ++k) s += a[size_t(i * 3 + k)] * b[size_t(k * 3 + j)];
            r[size_t(i * 3 + j)] = s;
        }
    return r;
}

// Copies a duplicate's loaded data over the character's object (kMerge).
template <class T> bool copyAs(scene::Object& dst, const scene::Object& src) {
    auto* d = dst.as<T>();
    const auto* s = src.as<T>();
    if (!d || !s) return false;
    scene::Directory* dir = d->dir;
    *d = *s;
    d->dir = dir;
    return true;
}

}  // namespace

// ---- ClipLibrary -------------------------------------------------------------

ClipSet* ClipLibrary::get(const std::string& fromArkPath, const std::string& rel) {
    if (rel.empty()) return nullptr;
    const std::string p = scene::findMiloRelative(milos_.data(), fromArkPath, rel);
    auto it = sets_.find(p);
    if (it != sets_.end()) return it->second.get();
    if (!milos_.data().exists(p)) {
        SDL_Log("char: no clip set %s (from %s)", p.c_str(), fromArkPath.c_str());
        sets_.emplace(p, nullptr);
        return nullptr;
    }
    try {
        auto set = std::make_unique<ClipSet>(milos_.load(p));
        ClipSet* s = set.get();
        sets_.emplace(p, std::move(set));
        return s;
    } catch (const std::exception& e) {
        SDL_Log("char: clip set %s: %s", p.c_str(), e.what());
        sets_.emplace(p, nullptr);
        return nullptr;
    }
}

ClipSet* ClipLibrary::byObject(const std::string& fromArkPath, scene::Directory& dir, const std::string& object) {
    if (object.empty()) return nullptr;
    for (auto& [owner, sub] : dir.subdirs)
        if (owner == object && sub) {
            auto& slot = inline_[sub.get()];
            if (!slot) slot = std::make_unique<ClipSet>(*sub, fromArkPath + ":" + object);
            return slot.get();
        }
    const scene::Object* o = dir.get(object);
    if (!o) return nullptr;
    const std::string proxy = scene::clipSetProxyFile(*o);
    if (proxy.empty()) return nullptr;
    // An outfit's object (the head's `visemes`) names its file from the
    // outfit's folder: the character's anim folder by file name then [I].
    if (!milos_.data().exists(scene::miloArkPath(scene::findMiloRelative(milos_.data(), fromArkPath, proxy)))) {
        const size_t gen = fromArkPath.rfind("/gen/");
        const size_t slash = proxy.find_last_of('/');
        if (gen != std::string::npos) return get("", fromArkPath.substr(0, gen) + "/anim/" + (slash == std::string::npos ? proxy : proxy.substr(slash + 1)));
    }
    return get(fromArkPath, proxy);
}

// ---- Character -------------------------------------------------------------------

Character::Character(const GameData& data, const std::string& path, ClipLibrary& clips, const std::map<std::string, std::string>& outfits)
    : path_(scene::miloArkPath(path)) {
    milo_ = scene::loadMilo(data, path_);
    scene::Directory& d = milo_->root();
    name_ = d.name;
    if (!d.self) throw std::runtime_error(path_ + ": no directory record");
    own_ = scene::decodeCharacterDir(*d.self);
    // Outfits (OutfitLoader, merged as they load).
    // A loader name starting with '+' is a Rock Band outfit piece (game/
    // rb_band.cpp): merged whatever the character's loaders are.
    for (const auto& [loader, file] : outfits)
        if (!file.empty() && (loader.rfind('+', 0) == 0 || d.get(loader))) loadOutfit(data, file);
    skeleton_.build(d);
    applyMeshHides();
    // LOD and shadow groups.
    for (const auto& l : own_->lods) lodGroups_.push_back(d.get(l.group) ? d.get(l.group)->as<scene::Group>() : nullptr);
    if (!own_->shadow.empty())
        if (auto* g = d.get(own_->shadow)) shadow_ = g->as<scene::Group>();
    if (!shadow_) shadow_ = outfitShadow_;
    // The rig.
    rig_ = std::make_unique<Rig>(d, skeleton_);
    // GD09_BLENDER_LEGACY=1: the code before GD09-088 (no blenders, rotate-to
    // drivers added) to show the bandcheck failing.
    static const bool legacy = [] {
        const char* e = SDL_getenv("GD09_BLENDER_LEGACY");
        return e && *e && *e != '0';
    }();
    for (const auto& o : d.objects)
        if (auto* bb = o->as<scene::CharBonesBlender>(); bb && !legacy) blenders_[bb->name].dest = bb->dest;
    // Drivers: their clip sets' channels into their bones (the servo, or a
    // blender and the bones it blends into).
    for (const auto& o : d.objects) {
        auto* drv = o->as<scene::CharDriver>();
        if (!drv) continue;
        ClipSet* set = drv->clips.empty() ? clips.byObject(path_, d, drv->clipsObject) : clips.get(path_, drv->clips);
        auto cd = std::make_unique<ClipDriver>(drv->name, set);
        cd->realign = drv->realign;
        cd->apply = legacy && drv->apply == ClipDriver::kApplyRotateTo ? uint32_t(ClipDriver::kApplyAdd) : drv->apply;
        const std::string wname = drv->name;
        Rig* rig = rig_.get();
        cd->weight = [rig, wname] { return rig->weightOf(wname); };
        cd->runScript = [this](const std::string& s) {
            if (runScript) runScript(s);
        };
        cd->sendStarved = [this](const std::string& m) {
            if (sendMessage) sendMessage(m);
        };
        Bones* target = bonesNamed(drv->bones);
        driverBones_[cd.get()] = target;
        if (set) {
            // RB lists a blender's channels in its dest too (0x8231F1C8 finds them there).
            for (const std::string* n = &drv->bones; target != &bones_;) {
                set->listChannels(*target, set->data().moveSelf);
                auto it = blenders_.find(*n);
                n = &it->second.dest;
                target = bonesNamed(*n);
            }
            set->listChannels(bones_, set->data().moveSelf);
        }
        driverByName_[drv->name] = cd.get();
        drivers_.push_back(std::move(cd));
    }
    // The servo's channels start at their bones' pose (GD09-108, GD09-110):
    // CharBonesMeshes ReallocateInternal (RB 0x82364508) [C] reads each
    // channel's mesh once its meshes are found: positions = the mesh's local
    // position, scales (0x8238E178) and quaternions (0x8238E4C0) from its
    // local matrix, the x / y / z angles (0x8238E328 / 358 / 388) from it too,
    // the rest 0. Bones::add starts every channel at 0 (a quaternion at the
    // identity), so a channel no driver had written yet put its bone there:
    // the drum kit's bone_R-cymbal_stand (rotation, written only by
    // right_crash.dmidi's crash clips) 141 degrees off its bind, and
    // bone_hihat_pos (position, written only by hihat.dmidi's clips) at the
    // stand's foot, 28 units under its bind: the hi-hat's stick targets on the
    // floor until the first hi-hat note, the drummer's arms stretched up to
    // 3 x and flipping (GD09-110). Channels the drivers write are unchanged
    // once written. GD09_SERVOBIND_LEGACY=1: all at 0 / the identity;
    // GD09_SERVOPOS_LEGACY=1: only the quaternions at the bind (D112).
    static const bool servoBindLegacy = [] {
        const char* e = SDL_getenv("GD09_SERVOBIND_LEGACY");
        return e && *e && *e != '0';
    }();
    if (!servoBindLegacy) {
        for (auto& c : bones_.channels()) {
            const std::string base = scene::CharBonesSamples::boneOf(c.name);
            if (startsWith(base, "bone_facing")) continue;
            int b = skeleton_.find(base + ".trans");
            if (b < 0) b = skeleton_.find(base + ".mesh");
            if (b < 0) continue;
            const scene::Xfm& x = skeleton_.bind(b);
            static const bool posLegacy = [] {
                const char* e = SDL_getenv("GD09_SERVOPOS_LEGACY");
                return e && *e && *e != '0';
            }();
            const auto& r = x.rot;
            if (!posLegacy) switch (c.type) {
                case scene::CharBonesSamples::kPos:
                    std::copy(x.pos.begin(), x.pos.end(), c.v);
                    break;
                case scene::CharBonesSamples::kScale:  // each axis row's length
                    for (int k = 0; k < 3; ++k) c.v[k] = std::sqrt(r[size_t(k * 3)] * r[size_t(k * 3)] + r[size_t(k * 3 + 1)] * r[size_t(k * 3 + 1)] + r[size_t(k * 3 + 2)] * r[size_t(k * 3 + 2)]);
                    break;
                // The inverse of axisRot [I: RB's angle readers not read].
                case scene::CharBonesSamples::kRotX: c.v[0] = std::atan2(r[5], r[4]); break;
                case scene::CharBonesSamples::kRotY: c.v[0] = std::atan2(r[6], r[0]); break;
                case scene::CharBonesSamples::kRotZ: c.v[0] = std::atan2(r[1], r[0]); break;
                default: break;
                }
            if (c.type == scene::CharBonesSamples::kQuat) {
                // The inverse of scene::quatToRot.
                const auto& m = x.rot;
                float q[4];
                const float tr = m[0] + m[4] + m[8];
                if (tr > 0) {
                    const float w = 0.5f * std::sqrt(1 + tr), k = 0.25f / w;
                    q[0] = (m[5] - m[7]) * k, q[1] = (m[6] - m[2]) * k, q[2] = (m[1] - m[3]) * k, q[3] = w;
                } else if (m[0] >= m[4] && m[0] >= m[8]) {
                    const float v = 0.5f * std::sqrt(std::max(0.0f, 1 + m[0] - m[4] - m[8])), k = 0.25f / v;
                    q[0] = v, q[1] = (m[1] + m[3]) * k, q[2] = (m[2] + m[6]) * k, q[3] = (m[5] - m[7]) * k;
                } else if (m[4] >= m[8]) {
                    const float v = 0.5f * std::sqrt(std::max(0.0f, 1 - m[0] + m[4] - m[8])), k = 0.25f / v;
                    q[0] = (m[1] + m[3]) * k, q[1] = v, q[2] = (m[5] + m[7]) * k, q[3] = (m[6] - m[2]) * k;
                } else {
                    const float v = 0.5f * std::sqrt(std::max(0.0f, 1 - m[0] - m[4] + m[8])), k = 0.25f / v;
                    q[0] = (m[2] + m[6]) * k, q[1] = (m[5] + m[7]) * k, q[2] = v, q[3] = (m[1] - m[3]) * k;
                }
                std::copy(q, q + 4, c.v);
            }
        }
    }
    // The servo's root channels and the pelvis (0x821884D8); "move self"
    // when the clips carry bone_facing_delta (0x821895C8).
    facingDeltaPos_ = bones_.find("bone_facing_delta.pos");
    facingDeltaRot_ = bones_.find("bone_facing_delta.rotz");
    facingPos_ = bones_.find("bone_facing.pos");
    facingRot_ = bones_.find("bone_facing.rotz");
    pelvis_ = skeleton_.find("bone_pelvis.trans");
    if (pelvis_ < 0) pelvis_ = skeleton_.find("bone_pelvis.mesh");
    moveSelf_ = facingDeltaPos_ >= 0;  // 0x821895C8 (the servo's enter)
    for (const auto& o : d.objects)
        if (o->as<scene::CharWalk>()) walk_ = std::make_unique<CharWalk>(*this);
    // The lip servo: its viseme clip set's channels in its own buffer
    // (0x82190DB0 -> 0x821A8368) and its eye entries.
    for (const auto& o : d.objects) {
        auto* f = o->as<scene::FaceFxLipSyncServo>();
        if (!f) continue;
        faceServo_ = f;
        faceSet_ = clips.get(path_, f->visemeSet);
        if (faceSet_) {
            faceSet_->listChannels(faceBones_, false);
            visemes_ = faceSet_->clip("visemes");
            neutral_ = faceSet_->clip("neutral");
        }
        for (const auto& e : f->entries) faceEntries_.emplace_back(skeleton_.find(e.object), e.axis);
        break;
    }
    // The first LOD shown.
    updateLod(1e30f);
}

Character::~Character() = default;

// A driver's or blender's bones by name: a CharBonesBlender's buffer, else
// the servo's (bone.servo, and any other name the port does not keep apart).
Bones* Character::bonesNamed(const std::string& name) {
    auto it = blenders_.find(name);
    return it == blenders_.end() ? &bones_ : &it->second.bones;
}

ClipDriver* Character::driver(const std::string& name) {
    auto it = driverByName_.find(name);
    return it == driverByName_.end() ? nullptr : it->second;
}

void Character::loadOutfit(const GameData& data, const std::string& outfitPath) {
    std::unique_ptr<scene::Milo> m;
    try {
        m = scene::loadMilo(data, outfitPath);
    } catch (const std::exception& e) {
        SDL_Log("char %s: outfit %s: %s", name_.c_str(), outfitPath.c_str(), e.what());
        return;
    }
    scene::Directory& d = milo_->root();
    scene::Directory& od = m->root();
    std::unique_ptr<scene::CharacterObj> oown;
    try {
        if (od.self) oown = scene::decodeCharacterDir(*od.self);
    } catch (const std::exception&) {
    }
    // Rock Band's outfit pieces [C data: char/<gender>/outfits]: a piece
    // (torso/gen/worntshirt_vintage) names its geometry milo in its
    // ObjectDir subdirs ("worntshirt/worntshirt_resource.milo", relative to
    // the piece's source folder) and sets that milo's material textures in
    // its (clothing_obj (target <mat>) (diffuse_tex ...) (normal_map ...)
    // (specular_map ...)) property. The geometry merges first, then the
    // piece (its textures), then the property [I: the OutfitLoader's
    // order, RB 0x8230F488, not read].
    std::vector<const scene::DataNode*> clothing;
    if (oown) {
        for (const std::string& sub : oown->objectDir.subdirs) {
            if (sub.empty()) continue;
            const std::string p = scene::findMiloRelative(data, outfitPath, sub);
            if (static const bool olog = SDL_getenv("GD09_OUTFITLOG") != nullptr; olog)
                SDL_Log("outfit %s: subdir %s -> %s%s", outfitPath.c_str(), sub.c_str(), p.c_str(), data.exists(p) ? "" : " (missing)");
            if (data.exists(p)) loadOutfit(data, p);
        }
        // Every array under the property holding a "target" (a struct of
        // key / value pairs, stored flat or as (key value) arrays).
        std::function<void(const scene::DataNode&)> collect = [&](const scene::DataNode& n) {
            bool hasTarget = false;
            for (size_t i = 0; i < n.children.size(); ++i) {
                const scene::DataNode& c = n.children[i];
                if (c.str == "target" || (!c.children.empty() && c.children[0].str == "target")) hasTarget = true;
            }
            if (hasTarget) clothing.push_back(&n);
            else
                for (const scene::DataNode& c : n.children) collect(c);
        };
        if (oown->header.hasProps) collect(oown->header.props);
    }
    // The outfit's LOD and shadow groups, as objects: they may share their
    // names with the character's (battleaxe's "shadow", the "lod0.grp"s),
    // which a lookup by name after the merge would mistake for the
    // character's own.
    std::vector<const scene::Group*> outfitLods;
    const scene::Group* outfitShadow = nullptr;
    if (oown) {
        for (const auto& l : oown->lods) outfitLods.push_back(od.get(l.group) ? od.get(l.group)->as<scene::Group>() : nullptr);
        if (!oown->shadow.empty() && od.get(oown->shadow)) outfitShadow = od.get(oown->shadow)->as<scene::Group>();
    }
    // 0x82158F30 per object of the outfit.
    std::vector<std::unique_ptr<scene::Object>> keep;
    for (auto& o : od.objects) {
        scene::Object* existing = d.get(o->name);
        if (!existing) {
            keep.push_back(std::move(o));  // kReplace: added
            continue;
        }
        if (startsWith(o->name, "bone_")) {
            // A group among the duplicates gets the outfit's members.
            if (auto* g = existing->as<scene::Group>())
                if (auto* og = o->as<scene::Group>())
                    for (const auto& n : og->objects)
                        if (std::find(g->objects.begin(), g->objects.end(), n) == g->objects.end()) g->objects.push_back(n);
            // The head's face rig (GD09-116, D121): each head outfit
            // (outfits/heads/gen/head_<n>.milo) carries its own facial
            // bones, placed for its own skull [C data: head_3's
            // bone_L-eye.mesh at 2.24 3.87 1.23 under bone_head.mesh, the
            // base character's (head_1's) at 2.64 4.33 1.51; 41 of the
            // head's 55 bones differ on heads 2..6, by up to 1.1 units; the
            // body pieces' bones all match the base's]. Its meshes (eye-L,
            // eyebrows, head<n>) are skinned to those places, and the viseme
            // set's Base poses the brows, lids and lips but never the eyes,
            // so a head on the base's bones wore its eyeballs 0.4..0.7 units
            // forward and out of the sockets (the singer's eyes "popping out
            // of the skull"). A head piece's bone under the same parent as
            // the character's gives it its place; a parentless one is the
            // piece's stub of the chain (bone_spine2, bone_head_nod) and stays
            // the character's [I: RB's outfit merge not read; the faces only
            // fit this way]. Only the heads: the instruments' and the kits'
            // bones (strings, nut, cymbals) stay as the port had them.
            // GD09_HEADBONES_LEGACY=1: every bone the character's.
            static const bool headBonesLegacy = [] {
                const char* e = SDL_getenv("GD09_HEADBONES_LEGACY");
                return e && *e && *e != '0';
            }();
            static const std::string kHeads = "/outfits/heads/";
            const bool headPiece = outfitPath.find(kHeads) != std::string::npos;
            const scene::Trans* ot = gfx::transOf(o.get());
            auto* et = const_cast<scene::Trans*>(gfx::transOf(existing));
            // The guitar's and the bass's own bones (C51, docs/spec/gd09_char_ik.md
            // section 5 [Q]): each instrument's resource milo
            // (char/instruments/<guitar|bass>/<model>/gen/<model>_resource.milo)
            // places its strum / fret / pegs targets, nut, bridge and string
            // spots for its own body [C data: telecaster02's bone_target_strum
            // at 2.83 -0.29 8.01, the character's at 3.61 0.55 4.88]. They take
            // the piece's place under the same rule as the heads' face rig [I:
            // RB's merge not read; measured: the premade guitarist's pick hand
            // out of reach 1.31 x -> in reach, the bassist 1.18 -> 1.08 x in
            // GD09_BANDCHECK]. GD09_INSTBONES_LEGACY=1: the character's bones.
            static const bool instBonesLegacy = SDL_getenv("GD09_INSTBONES_LEGACY") != nullptr;
            static const bool instBonesLog = SDL_getenv("GD09_INSTBONES_LOG") != nullptr;
            // gd09 C8: The Beatles' instruments (char/instrument/gen/<model>.milo)
            // load after the guitar rigging (char/rigging/gen/guitar_rh|lh), whose
            // placeholder copies of the same bones are not the model's [C data:
            // the rigging's bone_nut is scaled 10x (guitar_lh's six
            // bone_pos_stringNN too), its bone_target_fret sits at z 28.90 where
            // martin_d28's is at 16.99]; the strings (skinned to the nut) drew
            // long black spikes. The model's bones take their place by the same
            // rule [I]. GD09_P9INSTBONES_LEGACY=1: the rigging's bones.
            static const bool p9InstBonesLegacy = SDL_getenv("GD09_P9INSTBONES_LEGACY") != nullptr;
            const bool instPiece = !instBonesLegacy && (outfitPath.find("/instruments/guitar/") != std::string::npos ||
                                                        outfitPath.find("/instruments/bass/") != std::string::npos ||
                                                        (!p9InstBonesLegacy && (outfitPath.find("char/instrument/gen/guitar_") != std::string::npos ||
                                                                                 outfitPath.find("char/instrument/gen/bass_") != std::string::npos)));
            if (instPiece && ot && et && !ot->parent.empty() && ot->parent == et->parent) {
                if (instBonesLog)
                    SDL_Log("instbones %s %s: (%.2f %.2f %.2f) -> (%.2f %.2f %.2f)", outfitPath.c_str(), o->name.c_str(), double(et->local.pos[0]),
                            double(et->local.pos[1]), double(et->local.pos[2]), double(ot->local.pos[0]), double(ot->local.pos[1]), double(ot->local.pos[2]));
                et->local = ot->local, et->world = ot->world;
            }
            if (headPiece && ot && et && !ot->parent.empty() && ot->parent == et->parent) {
                outfitBoneLocal_[o->name] = ot->local;  // for the bandcheck's face line
                if (!headBonesLegacy) et->local = ot->local, et->world = ot->world;
            }
            continue;  // kKeep: the character's bone
        }
        const scene::Trans* t = gfx::transOf(o.get());
        if (t && startsWith(t->parent, "bone_")) {
            // kMerge: the character's object takes the outfit's data.
            copyAs<scene::TransObj>(*existing, *o) || copyAs<scene::Mesh>(*existing, *o) || copyAs<scene::Group>(*existing, *o);
        }
    }
    // The moved records leave empty slots in the outfit's list; drop them
    // (forEachObject walks the outfits too).
    od.objects.erase(std::remove(od.objects.begin(), od.objects.end(), nullptr), od.objects.end());
    for (auto& o : keep) {
        o->dir = &d;
        ++outfitObjects_;
        outfitAdded_[outfitPath].push_back(o.get());
        d.add(std::move(o));
    }
    // The outfit's LOD and shadow groups merged into the character's by
    // index (0x82158F30 on the outfit's directory: 0x821DC9E8 adds the
    // members, then the outfit's groups are deleted; here hidden). A shadow
    // group only the outfit has becomes the character's.
    auto merge = [&](const scene::Group* into, const scene::Group* from) {
        if (!into || !from || into == from) return;
        auto* g = const_cast<scene::Group*>(into);
        for (const auto& n : from->objects)
            if (std::find(g->objects.begin(), g->objects.end(), n) == g->objects.end()) g->objects.push_back(n);
        setShowing(from, false);
    };
    for (size_t i = 0; i < outfitLods.size() && i < own_->lods.size(); ++i) {
        const scene::Object* cg = d.get(own_->lods[i].group);
        merge(cg ? cg->as<scene::Group>() : nullptr, outfitLods[i]);
    }
    if (outfitShadow) {
        const scene::Object* cg = own_->shadow.empty() ? nullptr : d.get(own_->shadow);
        if (const scene::Group* g = cg ? cg->as<scene::Group>() : nullptr) merge(g, outfitShadow);
        else if (!outfitShadow_) outfitShadow_ = outfitShadow;
    }
    // The pieces' texture choices on the merged materials.
    for (const scene::DataNode* c : clothing) {
        auto value = [&](const char* key) -> std::string {
            for (size_t i = 0; i < c->children.size(); ++i) {
                const scene::DataNode& k = c->children[i];
                if (k.children.size() > 1 && k.children[0].str == key) return k.children[1].str;
                if (k.children.empty() && k.str == key && i + 1 < c->children.size()) return c->children[i + 1].str;
            }
            return {};
        };
        // The node holding a key (null: not in the property).
        auto node = [&](const std::string& key) -> const scene::DataNode* {
            for (size_t i = 0; i < c->children.size(); ++i) {
                const scene::DataNode& k = c->children[i];
                if (k.children.size() > 1 && k.children[0].str == key) return &k.children[1];
                if (k.children.empty() && k.str == key && i + 1 < c->children.size()) return &c->children[i + 1];
            }
            return nullptr;
        };
        auto number = [](const scene::DataNode& n) { return n.type == 1 ? n.asFloat() : float(int32_t(n.raw)); };
        // RB2's pieces set up to four materials: target with diffuse_tex,
        // normal_map, specular_map, specular_rgb (packed r | g << 8 | b << 16,
        // scene/ui_styles' unpackColor), specular_power, two_color,
        // two_color_mask, environ_map, custom_diffuse_tex; target2..4 the
        // same keys with the suffix [C data: e.g. female highwaterjeans_ripped
        // target2 legs_highwaterjeans_belt.mat diffuse_tex2 ..._belt_diffuse.tex
        // specular_rgb 16777215 specular_power 0.0; the geometry milo's
        // materials hold other values (torso_tanktop.mat spec 0 power 10,
        // the piece's 0xFFFFFF and 5)]. A key the piece leaves empty or out
        // keeps the material's own value [I: the hair pieces' values
        // already match their materials (longwavy 0x646464 = 0.39, 30)].
        for (const char* sfxC : {"", "2", "3", "4"}) {
            const std::string sfx = sfxC;
            scene::Object* mo = d.get(value(("target" + sfx).c_str()));
            auto* mat = mo ? mo->as<scene::Mat>() : nullptr;
            if (!mat) continue;
            auto set = [&](const char* key, std::string& field) {
                if (std::string v = value((std::string(key) + sfx).c_str()); !v.empty()) field = v;
            };
            set("diffuse_tex", mat->diffuseTex);
            set("normal_map", mat->normalMap);
            set("specular_map", mat->specularMap);
            set("two_color_mask", mat->twoColorMask);
            set("environ_map", mat->environMap);
            set("custom_diffuse_tex", mat->customDiffuseMap);
            if (const scene::DataNode* n = node("specular_rgb" + sfx); n && (n->type == 0 || n->type == 1)) {
                const uint32_t p = uint32_t(int32_t(number(*n)));
                mat->specularRgb = {float(p & 0xff) / 255.0f, float(p >> 8 & 0xff) / 255.0f, float(p >> 16 & 0xff) / 255.0f};
            }
            if (const scene::DataNode* n = node("specular_power" + sfx); n && (n->type == 0 || n->type == 1)) mat->specularPower = number(*n);
            if (const scene::DataNode* n = node("two_color" + sfx); n && n->type == 0) mat->twoColor = n->raw != 0;
        }
    }
    // What stays in the outfit's directory (its inline proxies: a head's
    // head_skin_proxy) resolves names in the character's, where the
    // outfit's objects went [I: RB merges the outfit into the character's
    // directory].
    od.parent = &d;
    outfits_.push_back(std::move(m));
}

const scene::Directory* Character::proxyDir(const std::string& owner) {
    const scene::Directory* found = nullptr;
    std::function<void(const scene::Directory&)> walk = [&](const scene::Directory& d) {
        for (const auto& [o, sub] : d.subdirs) {
            if (found || !sub) continue;
            if (o == owner) found = sub.get();
            else walk(*sub);
        }
    };
    forEachRoot([&](scene::Directory& root) {
        if (!found) walk(root);
    });
    return found;
}

const scene::Directory* Character::keepMilo(const GameData& data, const std::string& path) {
    for (const auto& m : linked_)
        if (m->path() == path) return &m->root();
    if (!data.exists(path)) return nullptr;
    try {
        linked_.push_back(scene::loadMilo(data, path));
    } catch (const std::exception& e) {
        SDL_Log("char %s: %s: %s", name_.c_str(), path.c_str(), e.what());
        return nullptr;
    }
    return &linked_.back()->root();
}

const scene::Directory* Character::linkMilo(const GameData& data, scene::Directory& into, const std::string& path) {
    for (const auto& m : linked_)
        if (m->path() == path) {
            if (std::find(into.linked.begin(), into.linked.end(), &m->root()) == into.linked.end()) into.linked.push_back(&m->root());
            return &m->root();
        }
    if (!data.exists(path)) return nullptr;
    try {
        linked_.push_back(scene::loadMilo(data, path));
    } catch (const std::exception& e) {
        SDL_Log("char %s: %s: %s", name_.c_str(), path.c_str(), e.what());
        return nullptr;
    }
    into.linked.push_back(&linked_.back()->root());
    into.clearIndex();
    return &linked_.back()->root();
}

void Character::setXfm(const scene::Xfm& x) { skeleton_.setRoot(x); }

void Character::teleport(const scene::Xfm& w) {
    // 0x82151D08: the waypoint's world transform, scale removed.
    scene::Xfm x = w;
    normalizeRows(x);
    setXfm(x);
    rig_->resetHair();
}

bool Character::worldOf(const std::string& name, scene::Xfm& out) {
    const int i = skeleton_.find(name);
    if (i < 0) return false;
    out = skeleton_.world(i);
    return true;
}

bool Character::showing(const scene::Object* o) const {
    auto it = showing_.find(o);
    if (it != showing_.end()) return it->second;
    const scene::Draw* d = gfx::drawOf(o);
    return !d || d->showing;
}

void Character::setDrawOnly(const std::string& group, const std::string& member) {
    if (const scene::Object* o = dir().get(group))
        if (const auto* g = o->as<scene::Group>()) drawOnly_[g] = member;
}

bool Character::ignoreDrawOnly = false;

std::string Character::drawOnly(const scene::Group& g) const {
    if (ignoreDrawOnly) return {};
    auto it = drawOnly_.find(&g);
    return it != drawOnly_.end() ? it->second : g.drawOnly;
}

void Character::setShowing(const std::string& name, bool on) {
    if (const scene::Object* o = dir().get(name)) setShowing(o, on);
}

void Character::updateLod(float screenSize) {
    const int n = int(own_->lods.size());
    if (n == 0) return;
    int i = std::clamp(minLod, 0, n - 1);
    for (; i < n - 1; ++i) {
        const float f = i < lod_ ? 1.09f : 0.91f;
        if (f * own_->lods[size_t(i)].screenSize <= screenSize) break;
    }
    if (i == lod_) return;
    // FUN_82151DE0: the old group hidden, the new shown.
    if (lod_ >= 0 && lod_ < int(lodGroups_.size()) && lodGroups_[size_t(lod_)]) setShowing(lodGroups_[size_t(lod_)], false);
    lod_ = i;
    for (int k = 0; k < int(lodGroups_.size()); ++k)
        if (lodGroups_[size_t(k)]) setShowing(lodGroups_[size_t(k)], k == lod_);
}

std::array<float, 4> Character::worldSphere() {
    const scene::Draw& dr = own_->rnd.draw;
    scene::Xfm base = skeleton_.root();
    if (!own_->sphereBase.empty())
        if (int i = skeleton_.find(own_->sphereBase); i >= 0) base = skeleton_.world(i);
    const auto c = xformPoint(base, {dr.sphere[0], dr.sphere[1], dr.sphere[2]});
    return {c[0], c[1], c[2], dr.sphere[3]};
}

// PoseMeshes 0x821A51E0: the channels into the bones' local transforms.
void Character::poseMeshes(Bones& bones, std::vector<int>& channelBone_, size_t& channelsMapped_) {
    auto& ch = bones.channels();
    if (channelsMapped_ != ch.size()) {
        channelBone_.assign(ch.size(), -1);
        for (size_t i = 0; i < ch.size(); ++i) {
            std::string base = scene::CharBonesSamples::boneOf(ch[i].name);
            if (startsWith(base, "bone_facing")) continue;
            int b = skeleton_.find(base + ".trans");  // 0x82192DD8
            if (b < 0) b = skeleton_.find(base + ".mesh");
            channelBone_[i] = b;
        }
        channelsMapped_ = ch.size();
    }
    std::vector<std::array<float, 3>> scales;
    for (size_t i = 0; i < ch.size(); ++i) {
        const int b = channelBone_[i];
        if (b < 0) continue;
        const auto& c = ch[i];
        scene::Xfm x = skeleton_.local(b);
        switch (c.type) {
        case scene::CharBonesSamples::kPos:
            x.pos = {c.v[0], c.v[1], c.v[2]};
            break;
        case scene::CharBonesSamples::kQuat: {
            scene::Quat q{c.v[0], c.v[1], c.v[2], c.v[3]};
            const float l = std::sqrt(q[0] * q[0] + q[1] * q[1] + q[2] * q[2] + q[3] * q[3]);
            if (l > 1e-12f)
                for (float& v : q) v /= l;
            else
                q = {0, 0, 0, 1};
            scene::quatToRot(q, x.rot);
            break;
        }
        case scene::CharBonesSamples::kRotX:
        case scene::CharBonesSamples::kRotY:
        case scene::CharBonesSamples::kRotZ:
            x.rot = axisRot(c.type - scene::CharBonesSamples::kRotX, c.v[0]);
            break;
        case scene::CharBonesSamples::kDRotX:
        case scene::CharBonesSamples::kDRotY:
        case scene::CharBonesSamples::kDRotZ:
            // Delta rotations (none on the disc): the rotation turned further.
            x.rot = mul3(axisRot(c.type - scene::CharBonesSamples::kDRotX, c.v[0]), x.rot);
            break;
        default:
            continue;
        }
        skeleton_.setLocal(b, x);
    }
    // Scale last: each axis row to the channel's length.
    for (size_t i = 0; i < ch.size(); ++i) {
        const int b = channelBone_[i];
        if (b < 0 || ch[i].type != scene::CharBonesSamples::kScale) continue;
        scene::Xfm x = skeleton_.local(b);
        for (int r = 0; r < 3; ++r) {
            float* row = &x.rot[size_t(r * 3)];
            const float l = std::sqrt(row[0] * row[0] + row[1] * row[1] + row[2] * row[2]);
            if (l > 1e-12f)
                for (int k = 0; k < 3; ++k) row[k] *= ch[i].v[r] / l;
        }
        skeleton_.setLocal(b, x);
    }
}

void Character::addSetChannels(ClipDriver* d, const ClipSet* set) {
    if (!d || !set) return;
    Bones* target = driverBones_.count(d) ? driverBones_[d] : &bones_;
    if (!target) target = &bones_;
    const bool ms = set->data().moveSelf;
    if (target != &bones_) set->listChannels(*target, ms);
    set->listChannels(bones_, ms);
    facingDeltaPos_ = bones_.find("bone_facing_delta.pos");
    facingDeltaRot_ = bones_.find("bone_facing_delta.rotz");
    facingPos_ = bones_.find("bone_facing.pos");
    facingRot_ = bones_.find("bone_facing.rotz");
    moveSelf_ = facingDeltaPos_ >= 0;
}

// CharServoBone Poll 0x82189408 after PoseMeshes: the root motion. Only
// with bone_facing_delta channels (+0xbc; 0x821884D8 looks the root channels
// up only then).
void Character::servoRoot(float dBeats) {
    auto& ch = bones_.channels();
    if (facingDeltaPos_ >= 0) {
        // 0x82188640: bone_facing applied to a transform (turned, then moved).
        auto facing = [&](scene::Xfm& x) {
            scene::Xfm f;
            if (facingRot_ >= 0) f.rot = axisRot(2, ch[size_t(facingRot_)].v[0]);
            if (facingPos_ >= 0) f.pos = {ch[size_t(facingPos_)].v[0], ch[size_t(facingPos_)].v[1], ch[size_t(facingPos_)].v[2]};
            x = scene::compose(x, f);
            normalizeRows(x);
        };
        // 0x821886E8: the delta in the transform's own frame, then its turn.
        auto delta = [&](scene::Xfm& x) {
            const float* p = ch[size_t(facingDeltaPos_)].v;
            for (int j = 0; j < 3; ++j) x.pos[size_t(j)] += x.rot[size_t(j)] * p[0] + x.rot[size_t(3 + j)] * p[1] + x.rot[size_t(6 + j)] * p[2];
            if (facingDeltaRot_ >= 0) {
                x.rot = mul3(x.rot, axisRot(2, ch[size_t(facingDeltaRot_)].v[0]));
                normalizeRows(x);
            }
        };
        if (!moveSelf_) {
            if (pelvis_ >= 0) {
                scene::Xfm pl = skeleton_.local(pelvis_);
                if (!moveChanged_) {
                    facing(pl);
                    skeleton_.setLocal(pelvis_, pl);
                } else {
                    // Switched off: the root takes what the pelvis leaves.
                    scene::Xfm a = skeleton_.root();
                    delta(a);
                    const scene::Xfm e = scene::compose(pl, a);
                    facing(pl);
                    skeleton_.setLocal(pelvis_, pl);
                    skeleton_.setRoot(scene::compose(inverse(pl), e));
                }
            }
        } else {
            if (!moveChanged_) {
                scene::Xfm r = skeleton_.root();
                delta(r);
                skeleton_.setRoot(r);
            } else if (pelvis_ >= 0) {
                // Switched on: the facing moves from the pelvis to the root.
                scene::Xfm a = skeleton_.local(pelvis_);
                facing(a);
                a = scene::compose(a, skeleton_.root());
                skeleton_.setRoot(scene::compose(inverse(skeleton_.local(pelvis_)), a));
            }
            regulateRoot(dBeats);
        }
        moveChanged_ = false;
    }
    // FUN_821885D0: the deltas cleared.
    if (facingDeltaPos_ >= 0) ch[size_t(facingDeltaPos_)].v[0] = ch[size_t(facingDeltaPos_)].v[1] = ch[size_t(facingDeltaPos_)].v[2] = 0;
    if (facingDeltaRot_ >= 0) ch[size_t(facingDeltaRot_)].v[0] = 0;
}

// 0x82188DC8.
void Character::regulateRoot(float dBeats) {
    if (!hasRegulate_ && !override_.hasSpot) return;
    ClipDriver* d = mainDriver();
    if (!d || d->chain().size() < 2) return;
    // The clip playing (the oldest node) and the one waiting to follow it.
    const auto& oldest = d->chain()[0];
    const auto& next = d->chain()[1];
    if (!(0 < next.delay)) return;
    float ahead = next.delay;
    float span = std::max(ahead * 0.6666667f, 2.0f);
    const Spot* spot = hasRegulate_ ? &regulate_ : nullptr;
    if (override_.hasSpot && oldest.clip == override_.clip) {
        ahead = override_.frame - oldest.frame;
        if (ahead <= 0) return;
        span = ahead * 0.6666667f;
        spot = &override_.spot;
    }
    if (!spot) return;
    scene::Xfm root = skeleton_.root();
    const float here[4] = {root.pos[0], root.pos[1], root.pos[2], 1};
    RootMotion m;
    m.start(oldest.clip, here, facingOf(root));
    m.integrate(oldest.frame, oldest.frame + ahead);
    const float k = dBeats / span;
    float off[3] = {override_.offset[0], override_.offset[1], override_.offset[2]};
    {
        const float c = std::cos(m.angle), sn = std::sin(m.angle);
        const float x = off[0] * c - off[1] * sn, y = off[0] * sn + off[1] * c;
        off[0] = x, off[1] = y;
    }
    const float p[3] = {m.pos[0] + off[0], m.pos[1] + off[1], m.pos[2] + off[2]};
    const auto corr = spotCorrection(*spot, p);
    for (int j = 0; j < 3; ++j) root.pos[size_t(j)] += corr[size_t(j)] * k;
    root.rot = mul3(root.rot, axisRot(2, spotTurn(*spot, m.angle) * k));
    skeleton_.setRoot(root);
}

void Character::setMoveSelf(bool on) {
    if (moveSelf_ == on) return;
    moveSelf_ = on;
    moveChanged_ = true;
}

void Character::setRegulate(const Spot* s) {
    hasRegulate_ = s != nullptr;
    if (s) regulate_ = *s;
}

void Character::teleport(const Spot& w) {
    teleport(w.xfm);
    setRegulate(&w);
}

std::array<float, 3> Character::boneOffsetAt(const scene::CharClipSamples& clip, float frame, const std::string& bone) {
    // 0x82194450 / 0x82192AD8 [I]: the bone's position from the root with
    // the clip alone posed at `frame` (the root motion is the servo's).
    const int b = skeleton_.find(bone);
    if (b < 0) return {0, 0, 0};
    std::vector<scene::Xfm> saved;
    for (int i = 0; i < skeleton_.size(); ++i) saved.push_back(skeleton_.local(i));
    const scene::Xfm root = skeleton_.root();
    skeleton_.setRoot(scene::Xfm{});
    Bones tmp;
    for (const auto& c : bones_.channels()) tmp.add(c.name);
    tmp.scaleAdd(clip, 1, frame, 0);
    std::vector<int> map;
    size_t mapped = 0;
    poseMeshes(tmp, map, mapped);
    const scene::Xfm w = skeleton_.world(b);
    for (int i = 0; i < skeleton_.size(); ++i) skeleton_.setLocal(i, saved[size_t(i)]);
    skeleton_.setRoot(root);
    return {w.pos[0], w.pos[1], w.pos[2]};
}

void Character::setRegulateOverride(const scene::CharClipSamples* clip, float frame, const Spot* spot, const std::string& bone) {
    override_.clip = clip;
    override_.frame = frame;
    override_.hasSpot = spot != nullptr;
    if (spot) override_.spot = *spot;
    override_.offset = clip && !bone.empty() ? boneOffsetAt(*clip, frame, bone) : std::array<float, 3>{0, 0, 0};
}

void Character::poll(RigContext ctx) {
    const double beat = ctx.beat;
    const float dB = ctx.dBeats, dS = ctx.dSeconds;
    ctx.pollDriver = [this, beat, dB, dS](const std::string& name) {
        if (ClipDriver* d = driver(name)) d->poll(beat, dB, dS, driverBones_[d]);
    };
    ctx.pollDrivers = [this, beat, dB, dS] {
        for (auto& d : drivers_) d->poll(beat, dB, dS, driverBones_[d.get()]);
    };
    ctx.pollBlender = [this](const std::string& name) {
        auto it = blenders_.find(name);
        if (it == blenders_.end()) return;
        it->second.bones.blendInto(*bonesNamed(it->second.dest));
        it->second.bones.clear();
    };
    ctx.pollServo = [this, dB] {
        poseMeshes(bones_, channelBone_, channelsMapped_);
        servoRoot(dB);
    };
    ctx.pollWalk = [this, dB](const std::string&) {
        if (walk_) walk_->poll(dB);
    };
    ctx.pollFace = [this, &ctx](const std::string&) { pollFace(ctx); };
    ctx.driverFlagWeight = [this](const std::string& drv, uint32_t flags) {
        ClipDriver* d = driver(drv);
        return d ? d->flagWeight(flags) : 0.0f;
    };
    rig_->poll(ctx);
    // C55 development aid: GD09_HANDWLOG=1 logs the hand IK weights
    // (left_hand.weight / right_hand.weight) against main.drv's kLeftArm /
    // kRightArm flag weight and its blend stack, every 15th poll.
    if (static const bool handwLog = SDL_getenv("GD09_HANDWLOG") != nullptr; handwLog) {
        static std::map<const void*, int> tick;
        ClipDriver* m = driver("main.drv");
        if (m && ++tick[this] % 15 == 0) {
            std::string stack;
            for (const auto& n : m->chain())
                if (n.clip) stack += " " + n.clip->name + "(" + std::to_string(n.weight).substr(0, 4) + "," + [&] { char b[16]; SDL_snprintf(b, sizeof b, "%x", n.clip->flags); return std::string(b); }() + ")";
            SDL_Log("handw %s beat %.2f: L %.3f R %.3f flagL %.3f flagR %.3f fret_add %.3f |%s", name_.c_str(), beat, double(rig_->weightOf("left_hand.weight")),
                    double(rig_->weightOf("right_hand.weight")), double(m->flagWeight(1)), double(m->flagWeight(2)), double(rig_->weightOf("fret_add.drv")), stack.c_str());
        }
    }
}

// CHAR_COMMON sync_objects' {char_mesh_hide $this} (RB 0x8235BB58 ->
// 0x8235B760) [C]: the flags of every CharMeshHide in the character (its
// outfits' too) ORed; then each hide's entry (drawable, flags) shows only
// when none of its flags is among them (0x8235AF50: showing = (flags & all)
// == 0); 16 on the disc (coats, skirts, leggings). GD09_MESHHIDE_LEGACY=1:
// not applied (the port before GD09-097).
void Character::applyMeshHides() {
    static const bool legacy = SDL_getenv("GD09_MESHHIDE_LEGACY") != nullptr;
    if (legacy) return;
    std::vector<const scene::CharMeshHide*> hides;
    uint32_t all = 0;
    forEachObject([&](scene::Object& o) {
        if (const auto* h = o.as<scene::CharMeshHide>()) hides.push_back(h), all |= h->flags;
    });
    static const bool log = SDL_getenv("GD09_BANDLOG") != nullptr;
    meshHidden_ = 0;
    for (const scene::CharMeshHide* h : hides)
        for (const auto& [name, flags] : h->hides) {
            scene::Object* o = h->dir ? h->dir->resolve(name) : nullptr;
            if (!o) o = milo_->root().get(name);
            auto* draw = const_cast<scene::Draw*>(gfx::drawOf(o));
            if (!draw) continue;
            draw->showing = (flags & all) == 0;
            if (!draw->showing) ++meshHidden_;
            if (log) SDL_Log("char %s: %s hides %s (flags %#x of %#x): %s", name_.c_str(), h->name.c_str(), name.c_str(), flags, all, draw->showing ? "shown" : "hidden");
        }
}

void Character::setRbFace(ClipSet* set, const std::vector<std::string>& names) {
    faceSet_ = set;
    faceBase_ = set ? set->clip("Base") : nullptr;
    faceClips_.clear();
    facePose_.clear();
    if (!faceBase_) return;
    faceBones_ = Bones();
    faceChannelBone_.clear();
    faceMapped_ = 0;
    set->listChannels(faceBones_, false);
    faceBlinkFrame_ = -1;
    for (const std::string& n : names) {
        if (n == "Blink") faceBlinkFrame_ = int(faceClips_.size());
        faceClips_.push_back(set->clip(n));
    }
    exp_ = expPrev_ = {};
    expGroup_.clear();
}

// GD09_EXPR_LEGACY=1: no expressions (the port before GD09-106).
static bool exprLegacy() {
    static const bool v = [] {
        const char* e = SDL_getenv("GD09_EXPR_LEGACY");
        return e && *e && *e != '0';
    }();
    return v;
}

bool Character::changeFaceGroup(const std::string& group) {
    if (exprLegacy() || !faceSet_ || !faceBase_) return false;
    // RB 0x822E4C58 [C]: FindClipGroup in expression.drv's clips (the face
    // set, CHAR_COMMON sync_objects); [I] the same group keeps its clip.
    if (group == expGroup_ && exp_.clip) return false;
    scene::CharClipGroup* g = faceSet_->group(group);
    if (!g) return false;
    // The clip with 0x80000 first (kExpressionFirst [I]), else the group's next.
    scene::CharClipSamples* clip = faceSet_->nextMatching(*g, 0x80000);
    if (!clip) clip = faceSet_->next(*g);
    if (!clip) return false;
    expGroup_ = group;
    startExpression(clip, clip->blendWidth);
    return true;
}

// CharDriver Play of the picked clip: the old one blends out over the new
// one's blend width (beats) [I: the driver's default blend].
void Character::startExpression(const scene::CharClipSamples* clip, float fadeBeats) {
    expPrev_ = exp_;
    exp_.clip = clip;
    exp_.frame = clip->startFrame;
    expFadeBeats_ = fadeBeats;
    expFade_ = expPrev_.clip && fadeBeats > 0 ? 0.0f : 1.0f;
    ++expPlayed_;
    static const bool log = SDL_getenv("GD09_BANDLOG") != nullptr;
    if (log) SDL_Log("char %s: expr %s %s (%.1f..%.1f, %s, blend %.2f)", name_.c_str(), expGroup_.c_str(), clip->name.c_str(), double(clip->startFrame),
                     double(clip->endFrame), (clip->playFlags & 0x200) ? "realtime" : "beats", double(fadeBeats));
}

void Character::advanceExpression(ExpPlay& e, float dBeats, float dSeconds) {
    if (!e.clip) return;
    e.frame += (e.clip->playFlags & 0x200) ? e.clip->framesPerSec * dSeconds : dBeats;
}

const Bones& Character::expressionPose(const ExpPlay& e) {
    if (expBones_.channels().size() != faceBones_.channels().size()) {
        expBones_ = Bones();
        for (const auto& c : faceBones_.channels()) expBones_.add(c.name);
    }
    for (auto& c : expBones_.channels()) c.weight = 0;
    expBones_.scaleDown(*e.clip, 0);
    expBones_.scaleAdd(*e.clip, 1, std::min(e.frame, e.clip->endFrame), 0);
    return expBones_;
}

const Bones& Character::facePoseOf(const scene::CharClipSamples& clip) {
    auto& b = facePose_[&clip];
    if (!b) {
        b = std::make_unique<Bones>();
        for (const auto& c : faceBones_.channels()) b->add(c.name);
        // The clip's own values: Bones::add starts a quaternion at the
        // identity (w 1), so adding the clip on top of it turned every face
        // bone whose rest is a half turn (w 0: bone_jaw, bone_chin) 90 degrees
        // off (GD09-097: the jaw swung into the neck, the face torn open).
        // GD09_FACEPOSE_LEGACY=1: added onto the identity as before.
        static const bool legacy = SDL_getenv("GD09_FACEPOSE_LEGACY") != nullptr;
        if (!legacy) b->scaleDown(clip, 0);
        b->scaleAdd(clip, 1, clip.startFrame, 0);
    }
    return *b;
}

float Character::faceRestSpread(const std::string& channel) {
    if (!faceBase_) return -1;
    const Bones& base = facePoseOf(*faceBase_);
    const int i = base.find(channel);
    if (i < 0 || base.channels()[size_t(i)].type != scene::CharBonesSamples::kQuat) return -1;
    auto unit = [](const float* v, float* q) {
        const float l = std::sqrt(v[0] * v[0] + v[1] * v[1] + v[2] * v[2] + v[3] * v[3]);
        for (int k = 0; k < 4; ++k) q[k] = l > 1e-12f ? v[k] / l : (k == 3 ? 1.0f : 0.0f);
    };
    float most = 0;
    for (const scene::CharClipSamples* c : faceSet_->clips()) {
        if (!c || c == faceBase_) continue;
        const Bones& p = facePoseOf(*c);
        if (p.channels()[size_t(i)].weight <= 0) continue;
        float q[4];
        unit(p.channels()[size_t(i)].v, q);  // an offset from Base
        most = std::max(most, 2 * std::acos(std::min(1.0f, std::fabs(q[3]))) * 57.29578f);
    }
    return most;
}

// FaceFxLipSyncServo Poll 0x8218E7E0 / 0x821A7978.
void Character::pollFace(const RigContext& ctx) {
    if ((lip_ || rbLipPoll) && visible && faceBase_) {
        // Rock Band: Base plus the lit visemes. Base is the face's absolute
        // rest; every other clip of the set (the visemes, the exp_*
        // expressions) holds offsets from it [C data: their bone_jaw.pos
        // 0..0.25 against Base's 0.31 0.91, their quaternions within 20
        // degrees of the identity, Base's a half turn]. Each lit viseme adds
        // its weight of its offset: positions w x a, rotations the identity
        // nlerped to a by w, composed onto the bone's (GD09-097: the port took
        // them as absolute poses, a - Base, which threw the lips 7..11 units
        // and turned the jaw 180 degrees while singing; GD09_FACEPOSE_LEGACY=1
        // keeps that) [I: RB's relative clip blend not read; composed on the
        // bone's side, the jaw opens on the open vowels].
        static const bool facePoseLegacy = SDL_getenv("GD09_FACEPOSE_LEGACY") != nullptr;
        // GD09_BLINK_LEGACY=1: the whole face x the servo's weight, nothing
        // when it is 0 (the port before GD09-106: the guitarists and the
        // drummer, weight owner singalong.weight, never blinked).
        static const bool blinkLegacy = [] {
            const char* e = SDL_getenv("GD09_BLINK_LEGACY");
            return e && *e && *e != '0';
        }();
        const float servoWeight = faceServo_ ? rig_->weightOf(faceServo_->name) : 1.0f;
        std::vector<float> values;
        for (const auto& [b, axis] : faceEntries_) values.push_back(b >= 0 ? facefx::eyeAngle(skeleton_.local(b).rot.data(), axis) : 0.0f);
        facefx::FacePose pose;
        // The expression clip runs on its own driver (expression.drv), whatever the servo does.
        if (exp_.clip) {
            advanceExpression(exp_, ctx.dBeats, ctx.dSeconds);
            advanceExpression(expPrev_, ctx.dBeats, ctx.dSeconds);
            if (expFade_ < 1) expFade_ = expFadeBeats_ > 0 ? std::min(1.0f, expFade_ + ctx.dBeats / expFadeBeats_) : 1.0f;
            if (expFade_ >= 1) expPrev_ = {};
            // BandCharacter poll (RB 0x822E6360) [C]: the clip done, another of the group.
            if (exp_.frame >= exp_.clip->endFrame && exp_.clip->endFrame > exp_.clip->startFrame)
                if (scene::CharClipGroup* g = faceSet_->group(expGroup_))
                    if (scene::CharClipSamples* next = faceSet_->next(*g)) startExpression(next, next->blendWidth);
        }
        blinkValue_ = -1;
        rig_->setBlinkValue(-1);
        if ((blinkLegacy && servoWeight <= 0) ||
            !(lip_ ? lip_->poll(ctx.faceSongSeconds, ctx.faceUiSeconds, values.data(), values.size(), pose) : rbLipPoll(ctx, pose)))
            return;
        // FaceFxLipSyncServo Poll (RB 0x82324110) [C]: the node whose clip is
        // the set's Blink goes in at its full value (enable_blink its only
        // gate, TRUE but for the band snapshot), kept at +0x10c for the eyes;
        // the other nodes x the servo's weight.
        blinkValue_ = 0;
        for (const auto& f : pose.frames)
            if (f.frame == faceBlinkFrame_) blinkValue_ = f.weight;
        rig_->setBlinkValue(blinkValue_);
        const Bones& base = facePoseOf(*faceBase_);
        auto& out = faceBones_.channels();
        for (size_t i = 0; i < out.size(); ++i) {
            std::copy(std::begin(base.channels()[i].v), std::end(base.channels()[i].v), out[i].v);
            out[i].weight = base.channels()[i].weight;
        }
        auto qmul = [](const float* x, const float* y, float* r) {
            r[0] = x[3] * y[0] + x[0] * y[3] + x[1] * y[2] - x[2] * y[1];
            r[1] = x[3] * y[1] - x[0] * y[2] + x[1] * y[3] + x[2] * y[0];
            r[2] = x[3] * y[2] + x[0] * y[1] - x[1] * y[0] + x[2] * y[3];
            r[3] = x[3] * y[3] - x[0] * y[0] - x[1] * y[1] - x[2] * y[2];
        };
        // An offset layer (a viseme, an expression) at weight w onto the face.
        auto layer = [&](const Bones& vis, float w) {
            for (size_t i = 0; i < out.size(); ++i) {
                const auto& a = vis.channels()[i];
                const auto& b = base.channels()[i];
                if (a.weight <= 0 || b.weight <= 0) continue;
                if (out[i].type == scene::CharBonesSamples::kQuat) {
                    float d[4] = {a.v[0], a.v[1], a.v[2], a.v[3]};
                    if (facePoseLegacy) {
                        const float qb[4] = {-b.v[0], -b.v[1], -b.v[2], b.v[3]};
                        qmul(a.v, qb, d);
                    }
                    if (d[3] < 0) d[0] = -d[0], d[1] = -d[1], d[2] = -d[2], d[3] = -d[3];
                    float dw[4] = {d[0] * w, d[1] * w, d[2] * w, 1 - w + d[3] * w};
                    const float n = std::sqrt(dw[0] * dw[0] + dw[1] * dw[1] + dw[2] * dw[2] + dw[3] * dw[3]);
                    if (n > 0) dw[0] /= n, dw[1] /= n, dw[2] /= n, dw[3] /= n;
                    float* q = out[i].v;
                    float r[4];
                    if (facePoseLegacy) qmul(dw, q, r);
                    else qmul(q, dw, r);  // in the bone's own frame (the other side shut the jaw into the lip)
                    std::copy(r, r + 4, q);
                } else if (facePoseLegacy) {
                    for (int k = 0; k < 4; ++k) out[i].v[k] += w * (a.v[k] - b.v[k]);
                } else {
                    for (int k = 0; k < 3; ++k) out[i].v[k] += w * a.v[k];
                }
            }
        };
        // expression.drv under the visemes, at its own weight [I: its place
        // in the servo's blend not read].
        if (exp_.clip) {
            const float we = rig_->weightOf("expression.drv");
            if (expPrev_.clip && we * (1 - expFade_) > 0) layer(expressionPose(expPrev_), we * (1 - expFade_));
            if (we * expFade_ > 0) layer(expressionPose(exp_), we * expFade_);
        }
        for (const auto& f : pose.frames) {
            if (f.frame < 0 || size_t(f.frame) >= faceClips_.size() || !faceClips_[size_t(f.frame)]) continue;
            const float w = f.weight * (!blinkLegacy && f.frame == faceBlinkFrame_ ? 1.0f : servoWeight);
            if (w == 0) continue;
            layer(facePoseOf(*faceClips_[size_t(f.frame)]), w);
        }
        // r69 C development aid: GD09_FACELOG=<character part>: every 20th
        // face pose, the lit frames' weights and the jaw / chin / lower lip
        // channels against Base (position offset, rotation degrees).
        if (static const char* fl = SDL_getenv("GD09_FACELOG"); fl && *fl && name_.find(fl) != std::string::npos && facePoses_ % 20 == 0) {
            std::string lit;
            float sum = 0;
            for (const auto& f : pose.frames)
                if (f.weight != 0) lit += " " + std::to_string(f.frame) + ":" + std::to_string(f.weight).substr(0, 4), sum += f.weight;
            std::string ch;
            for (size_t i = 0; i < out.size(); ++i) {
                const std::string& n = out[i].name;
                if (n.find("jaw") == std::string::npos && n.find("chin") == std::string::npos && n.find("lowlip") == std::string::npos) continue;
                const auto& b = base.channels()[i];
                char buf[160];
                if (out[i].type == scene::CharBonesSamples::kQuat) {
                    const float dt = std::fabs(out[i].v[0] * b.v[0] + out[i].v[1] * b.v[1] + out[i].v[2] * b.v[2] + out[i].v[3] * b.v[3]);
                    SDL_snprintf(buf, sizeof buf, " %s rot %.1fdeg", n.c_str(), double(2 * std::acos(std::min(1.0f, dt)) * 57.29578f));
                } else {
                    SDL_snprintf(buf, sizeof buf, " %s pos %+.2f %+.2f %+.2f (base %.2f %.2f %.2f)", n.c_str(), double(out[i].v[0] - b.v[0]), double(out[i].v[1] - b.v[1]),
                                 double(out[i].v[2] - b.v[2]), double(b.v[0]), double(b.v[1]), double(b.v[2]));
                }
                ch += buf;
            }
            SDL_Log("facelog %s pose %ld exp %.2f lit sum %.2f:%s |%s", name_.c_str(), long(facePoses_), double(exp_.clip ? rig_->weightOf("expression.drv") : 0.0f), double(sum), lit.c_str(), ch.c_str());
        }
        poseMeshes(faceBones_, faceChannelBone_, faceMapped_);
        lastFace_ = std::move(pose);
        ++facePoses_;
        return;
    }
    if (!lip_ || !visible || !visemes_) return;
    std::vector<float> values;
    for (const auto& [b, axis] : faceEntries_) values.push_back(b >= 0 ? facefx::eyeAngle(skeleton_.local(b).rot.data(), axis) : 0.0f);
    facefx::FacePose pose;
    if (!lip_->poll(ctx.faceSongSeconds, ctx.faceUiSeconds, values.data(), values.size(), pose)) return;
    faceBones_.scaleDown(*visemes_, 0);
    for (const auto& f : pose.frames) faceBones_.scaleAdd(*visemes_, f.weight, float(f.frame), 0);
    // The rest of the weight to the identity: w += residual (-= when w < 0).
    for (auto& c : faceBones_.channels())
        if (c.type == scene::CharBonesSamples::kQuat) c.v[3] += c.v[3] >= 0 ? pose.residual : -pose.residual;
    if (neutral_) faceBones_.rotateBy(*neutral_, neutral_->startFrame);
    poseMeshes(faceBones_, faceChannelBone_, faceMapped_);
    lastFace_ = std::move(pose);
    ++facePoses_;
}

std::vector<std::string> Character::unresolvedBones() const {
    std::vector<std::string> v;
    dir().forEach([&](scene::Object& o) {
        auto* m = o.as<scene::Mesh>();
        if (!m) return;
        for (const auto& b : m->bones)
            if (!m->dir || !m->dir->resolve(b.name)) v.push_back(m->name + ":" + b.name);
    });
    return v;
}

}  // namespace chr
