// SPDX-License-Identifier: LicenseRef-GDE-PolyForm-NC-1.0.0-plus-terms
// Guitar Dream Engine, https://github.com/mbracali/prj-gd-engine. See LICENSE and LICENSE-ADDITIONAL-TERMS.md.
#pragma once

#include <cstdint>
#include <memory>
#include <mutex>
#include <string>
#include <unordered_map>
#include <vector>

#include "data/anim.h"
#include "data/qb.h"
#include "data/scene.h"
#include "data/texture.h"

class Disc;
class Globals;

// GH3's band members (docs/band.md): who plays a song (create_band,
// scripts\guitar\guitar_character.qb), what each one is made of (the
// Musician_Profiles entry, its musician_body / musician_instrument
// descriptions, guitar_band_profile(_data).qb) and the files that holds:
// the body and instrument skins (.skin skinned to the profile's skeleton in
// ZONES/global.pak), their textures, and the animation clips of the body's
// anims pak, perm_anims.pak and the song's pak. Rendering-free.
class Pak;

namespace band {

enum class Role : uint8_t { Guitarist, Bassist, Drummer, Vocalist };
const char* roleName(Role r);

// One member as create_band chose it.
struct Member {
    Role role = Role::Guitarist;
    uint32_t object = 0;           // the composite object's name: Guitarist, Bassist, Drummer, vocalist
    const qb::Struct* profile = nullptr;  // the Musician_Profiles entry
    std::string profileName;       // "Axel"
    uint32_t body = 0;             // musician_body desc_id
    uint32_t instrument = 0;       // musician_instrument desc_id (0: none)
    uint32_t skeleton = 0;         // the .ske key (Skeleton, or skeleton2 for outfit 2)
    int outfit = 1, style = 1;
    float scale = 1;               // the profile's uniform scale [C script create_guitarist]

    // gh4 (World Tour engine, docs/band.md "gh4"): the character is its
    // appearance's CAS parts (band_builder_create_band, create_band_member).
    bool gh4 = false;
    uint32_t part = 0;                     // guitar, rhythm, bass, drum, vocals (band_builder part)
    std::vector<std::string> meshes;       // the parts' 'models/...skin' paths (body first)
    std::vector<uint32_t> meshParts;       // each mesh's CAS part array (cas_body, CAS_Full_Body, CAS_Guitar_Body, ...)
    const qb::Struct* animPart = nullptr;  // the anim struct's member: anim_set, strum_anims, finger_anims, ...
    std::vector<std::string> animPaks;     // disc paths of the paks with its clips
    bool female = false;                   // Band_IsFemale: is_female of the full body / FemalePhysique
    uint32_t animStruct = 0;               // the body's anim_struct (car_male_anim_struct, ...)
    const qb::Struct* fullBody = nullptr;  // the CAS_Full_Body desc (ragdoll_path, accessory_bones), null for a CAS body
    // A CAS body (no CAS_Full_Body): cas_create_a_rocker_male / _female (its
    // ragdoll and accessory_bones), and the parts that bring accessory
    // bones: cas_process_accessory_part merges each part's acc_bones from
    // its acc_skeleton into the skeleton (skeleton_mergeskeleton) and from
    // its acc_ragdoll into the ragdoll (ragdoll_mergeragdoll) [C scripts
    // cas_bone_merging.qb, data cas_acc_bones.pak].
    const qb::Struct* casBody = nullptr;
    struct AccPart {
        uint32_t skeleton = 0, ragdoll = 0;  // acc_skeleton, acc_ragdoll (cas_acc_bones.pak's .ske / .rag)
        std::vector<uint32_t> bones;         // acc_bones
    };
    std::vector<AccPart> accParts;
    // gh4 CAS materials, resolved from the appearance when the member is
    // chosen and applied once when its model is built, in this order
    // (docs/spec/gd07_cas_materials.md): texture swaps (replace / with /
    // in), then material colours (material_groups, set_materials,
    // chosen_materials through the desc's shader variable_mappings).
    struct TexSwap {
        uint32_t target = 0;     // the part whose meshes' textures change (in, else the holder)
        std::string from, with;  // the paths as the desc spells them
    };
    std::vector<TexSwap> texSwaps;
    struct MatValue {
        uint32_t part = 0;                // the part whose materials take it
        std::vector<uint32_t> materials;  // the group's material names
        bool allMaterials = false;        // modify_all_materials: every material of the part (up to 32)
        uint32_t var = 0;                 // the shader constant's name key (m_psPass0MaterialColor, ...)
        float v[4] = {0, 0, 0, 0};
        int count = 0;  // components written (x.. ; 3: w keeps the material's)
    };
    std::vector<MatValue> matValues;
    // Cap composites (spec 8, 10-13), the build's last step: a new image for
    // `material`'s `baseTex` texture of `part`, the layers drawn over it in
    // order (base, pre_layer, layers, post_layer).
    struct CapLayer {
        std::string texture;      // .img path ("" with text: a font layer, not drawn [I])
        uint32_t textureKey = 0;  // the data's checksum of it (the descs hold keys)
        bool text = false;
        uint8_t r = 250, g = 250, b = 250, a = 255;  // color_lookup_table diffuse RGB, a% x 2.55
        int flags = 0;                                // 4 colour through texture alpha, 8/16 mirror X/Y
        float xTrans = 0, yTrans = 0;                 // percent x 0.01
        float xScale = 1, yScale = 1;                 // 1 / (percent x 0.01)
        float rot = 0, xSkew = 0, ySkew = 0;          // x 0.001, x 0.01, x 0.01
        bool transform = false;                       // `layers` entries (pre/post layers: none)
    };
    struct Cap {
        uint32_t part = 0, material = 0;
        std::string baseTex;
        uint32_t baseKey = 0;  // the data's checksum of base_tex
        std::vector<CapLayer> layers;
    };
    std::vector<Cap> caps;
    // gh4 CAS face shape (docs/spec/gd07_face_deform.md): the preset's
    // cas_body.bones sliders mapped through the body desc's deform_bones
    // groups (spec 2-4), then the physique's additional_bone_transforms
    // (spec 7). Baked once into the parts' vertices when the model is built
    // (spec 6), before poly removal. Empty with GD07_FACEDEFORM_LEGACY=1.
    struct BoneTweak {
        uint32_t bone = 0, group = 0;  // group 0: a physique transform
        bool hasScale = false, hasTrans = false, hasRot = false;
        float scale[3] = {0, 0, 0}, trans[3] = {0, 0, 0}, rot[3] = {0, 0, 0};  // scale is added to 1
        bool noPropagate = false, stopPropagate = false;
    };
    std::vector<BoneTweak> boneTweaks;
    uint32_t deformSkel = 0;                  // the body desc's deform_skel (GH_Male_Deform)
    std::vector<std::string> deformMeshes;    // per `meshes` entry: its deform .skin ("": not deformed)
};

// The band of a one-player song in `zone` (create_band with
// current_num_players = 1): the guitarist from player1_status (character_id,
// outfit, style, instrument_id), the drummer, the bassist (the song's
// `bassist` profile or 'bassist'), the vocalist (the song's `singer`: none,
// female, bret; the _alt microphone in z_wikker, z_budokan, z_hell). z_credits:
// the guitarist alone. Empty when $disable_band = 1.
std::vector<Member> chooseBand(const Globals& g, const std::string& zone, uint32_t songKey);

// A member from a profile struct as create_band_member gets it (the
// Musician_Profiles entry with musician_body / musician_instrument desc_ids
// and outfit; the menus' composite objects, ui/menu_objects.h): the role
// from the object's name (else the profile's type). `profile` must outlive
// the member; ids not in the desc arrays become 0.
Member memberOf(const Globals& g, uint32_t object, const qb::Struct& profile);
// A Musician_Profiles entry by name (case-insensitive), or null.
const qb::Struct* findProfile(const Globals& g, const std::string& name);
// The musician_body / musician_instrument entry with this desc_id, or null.
const qb::Struct* bodyDesc(const Globals& g, uint32_t descId);
const qb::Struct* instrumentDesc(const Globals& g, uint32_t descId);
// A desc's 'pak\models\...\x.pak' as a disc path (DATA/COMPRESSED/PAK/x.pak.xen) [C data: every desc's pak is there].
std::string pakPath(const std::string& qbPath);

// gh4: band_builder_create_band's members for `song` (the song struct's
// band, player 1's character on its part), empty when there is no gh4
// profile data (then chooseBand is GH3's).
std::vector<Member> chooseBandGh4(const Globals& g, uint32_t songKey);
// gh4: a member from a musician profile (Preset_Musician_Profiles_*: name,
// appearance) playing `part` (guitar, rhythm, bass, drum, vocals; 0: none,
// the front end's). `songKey` 0: no song.
bool memberGh4(const Globals& g, const qb::Struct& profile, uint32_t object, uint32_t part, uint32_t songKey, Member& out);
// gh4: a musician profile by its name key (find_profile_by_id), or null.
const qb::Struct* findProfileGh4(const Globals& g, uint32_t id);
// get_anim_struct_member's song struct (<anim_struct>_<song name>, its _alt)
// looked up in the globals, else in `songFiles` (the song pak's QB, which a
// song loads into the globals only later: load_songqpak): the member's
// animPart and its pak. False when neither has it.
bool songAnimPart(const Globals& g, const std::vector<qb::File>& songFiles, uint32_t songKey, Member& m);

// Every playable body: one Member per musician_body entry with a profile
// (every character, outfit and style; the bassist, drummer and singers),
// and one per musician_instrument entry on a member of the matching type
// (--chartest).
std::vector<Member> everyBody(const Globals& g);
// gh4: every locked preset talent (an appearance with CAS_Full_Body) on each
// of its allowed_parts, as memberGh4 builds it for `songKey` (--chartest).
std::vector<Member> everyTalentGh4(const Globals& g, uint32_t songKey);
std::vector<Member> everyInstrument(const Globals& g);
// gh4: standalone instrument-only members from the preset talents' appearances
// (only the instrument parts, no body, on the default rocker skeleton; one per
// distinct mesh set), for the Explore screen's Guitars/Bass/Drums/Mics groups.
std::vector<Member> everyInstrumentGh4(const Globals& g);

using ClipMap = std::unordered_map<uint32_t, std::shared_ptr<const anim::Clip>>;

// What every member shares: the skeletons (ZONES/global.pak) and
// perm_anims.pak's clips (hands, strums, the rig defaults).
// The .ska clips of a pak, by short and full name key.
ClipMap readPakClips(const Pak& pak);

class Library {
public:
    // Throws std::runtime_error.
    void load(const Disc& disc);
    // One library per disc, loaded once and shared by the menus' characters,
    // every song's band, crowd and peds (it took 0.5 s each time: owner 1.7).
    // Thread-safe (a song's venue loads on a worker thread). Throws.
    static std::shared_ptr<Library> shared(const Disc& disc);
    const anim::Skeleton* skeleton(uint32_t key) const {
        auto it = skeletons_.find(key);
        return it == skeletons_.end() ? nullptr : &it->second;
    }
    const ClipMap& permClips() const { return perm_; }
    // A song pak's clips (the singer's lip-sync facial anims), cached.
    const ClipMap& songClips(const Disc& disc, const std::string& song);

private:
    std::unordered_map<uint32_t, anim::Skeleton> skeletons_;
    ClipMap perm_;
    std::unordered_map<std::string, ClipMap> songs_;
    std::mutex songsMutex_;  // songClips' cache (a shared library)
};

// One part (body or instrument): its skin and where it came from.
struct Part {
    std::string pak;
    uint32_t casPart = 0;  // gh4: the CAS part array it came from (Member::meshParts)
    scene::Scene scene;
};

// A loaded member.
struct Model {
    Member member;
    const anim::Skeleton* skeleton = nullptr;
    // gh4 CAS body: the skeleton with its parts' accessory bones merged in
    // (Member::accParts); `skeleton` points at it.
    std::shared_ptr<const anim::Skeleton> mergedSkeleton;
    std::vector<Part> parts;  // body first, then the instrument
    std::unordered_map<uint32_t, gh3tex::Texture> textures;
    // gh4 CAS bone tweaks on the main rig (docs/spec/gd07_face_deform.md 5-7,
    // docs/spec/gd07_cas_hair_mouth.md card 40 item 4): applied to the posed
    // bones every frame after the face / body clips (render/band_anim.cpp).
    // A main bone b's local L (to its main parent) becomes
    // G1 * tweak(G0^-1 * L): G0 / G1 its deform-skeleton parent's frame,
    // relative to b's main parent's, before / after the tweaks (the tweak
    // bones the main rig lacks: Bone_Scale_*, Bone_Trans_*, Bone_Rot_*);
    // tweak: the offset scaled by `s` (the scale the parent passes) plus
    // `trans`, the rotation times `rot`. Column-vector 3x4 rows.
    // Empty with GD07_FACE_RIG_LEGACY=1 (card 29's bake alone).
    struct RigTweak {
        uint32_t bone = 0;
        float g0inv[12] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0}, g1[12] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0};
        float s[3] = {1, 1, 1}, trans[3] = {0, 0, 0};
        float rot[9] = {1, 0, 0, 0, 1, 0, 0, 0, 1};
        float acc[3] = {1, 1, 1};  // the bone's vertex scale (GD07_FACE_RIG_NOBAKE only)
    };
    std::vector<RigTweak> rigTweaks;  // face first, then the physique
    // Card 57 (docs/spec/gd07_face_deform.md, Card 55 items 4, 5, 7): the
    // spec's per-frame rig. Per main-rig bone: a translation ADDED to the
    // clip's local translation, a rotation composed after the clip's, and
    // its bone scale (1 = none) applied when local turns into model space
    // (children's offsets scaled by what it passes). Skinning keeps the
    // file's inverse binds; the baked vertices were stored so that the
    // neutral (bind) pose skins them to the baked shape, the bone's own
    // `scale` folded in (every skinning path shows it, the ragdolls' too).
    // Empty with GD07_FACE_SYNC_LEGACY=1 (card 45's rigTweaks instead).
    struct BoneShape {
        uint32_t bone = 0;
        float trans[3] = {0, 0, 0};
        float rot[4] = {0, 0, 0, 1};    // x y z w, column-vector convention of render/band_anim
        float scale[3] = {1, 1, 1};     // the bone's own vertex scale (in its frame; in the stored vertices)
        float pass[3] = {1, 1, 1};      // the scale its children's offsets get
    };
    std::vector<BoneShape> boneShapes;
    // GD07_FACE_SYNC_LOG=1 only: the body parts' vertices before the shape
    // (`orig`) and the baked shape (`target`), for the animator's checks.
    struct FaceRef {
        size_t part = 0, mesh = 0;
        std::vector<std::array<float, 3>> orig, target;
    };
    std::vector<FaceRef> faceRefs;
    ClipMap clips;  // the body pak's and anims pak's, then perm_anims and the song's
    // Card 257: AnimEvents_TempoMatching (PAK/animq.pak.xen,
    // scripts\game\anim\animevents_tempomatching.qb): per clip key its
    // beat-marker times (s), the `tempo_matching` anim-event track (gh4 only).
    std::shared_ptr<const std::unordered_map<uint32_t, std::vector<float>>> tempoMarkers;
    const anim::Clip* clip(uint32_t key) const {
        auto it = clips.find(key);
        return it == clips.end() ? nullptr : it->second.get();
    }
};

// Loads a member's paks (body 0 with an instrument: the instrument alone). `song`: the song whose pak holds extra clips ("" none).
// Null and `error` on failure.
std::unique_ptr<Model> loadModel(const Disc& disc, const Globals& g, Library& lib, const Member& m, const std::string& song,
                                 std::string& error);
// gh4: a file of the CAS paks by its name key (a part's acc_skeleton .ske or
// acc_ragdoll .rag in cas_acc_bones.pak); empty when absent.
std::vector<uint8_t> casFile(const Disc& disc, uint32_t key);
// A copy of a model loadModel kept (the last 8), or null: nothing is read.
// Thread-safe, as loadModel is.
std::unique_ptr<Model> cachedModel(const Disc& disc, const Member& m, const std::string& song);

}  // namespace band
