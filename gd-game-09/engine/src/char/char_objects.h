// SPDX-License-Identifier: LicenseRef-GDE-PolyForm-NC-1.0.0-plus-terms
// Guitar Dream Engine, https://github.com/mbracali/prj-gd-engine. See LICENSE and LICENSE-ADDITIONAL-TERMS.md.
#pragma once

#include <array>
#include <cstdint>
#include <map>
#include <memory>
#include <string>
#include <utility>
#include <vector>

#include "data/bytes.h"
#include "scene/objects.h"

// GH2's character classes (char/ milos, the venues' band slots), as their
// Load routines in the Xbox 360 executable read them (docs/band.md; each
// Load / PreLoad / PostLoad found through the class's RTTI type descriptor
// -> vtable). Every record of every class on the disc decodes exactly to its
// end marker (--chartest). Field names come from each class's SyncProperty
// strings where the executable names them; "Q:" marks names that are still
// guesses. ObjPtr fields are object names (resolved in the character's
// directory at run time).
//
// Record = the class's own u32 revision, then its fields. "hdr" below is the
// Hmx::Object header (0x82315350, Object::header); "Wt" is CharWeightable
// (0x8216A190: u32 rev, f32 weight, rev > 1: ObjPtr weight_owner).

namespace scene {

// CharWeightable (0x8216A190).
struct CharWeightable {
    uint32_t revision = 0;
    float weight = 1;
    std::string weightOwner;  // rev > 1: the weightable whose weight is used (empty / self = own)
};

// ---- clips --------------------------------------------------------------

// CharBonesSamples (header 0x821A3030, data 0x821A1500): the channels of a
// set and its samples, decoded to floats.
struct CharBonesSamples {
    // Channel types by name suffix (0x8215D520; table 0x82741638).
    enum Type { kPos = 0, kScale = 1, kQuat = 2, kRotX = 3, kRotY = 4, kRotZ = 5, kDRotX = 6, kDRotY = 7, kDRotZ = 8, kNone = 10 };
    struct Bone {
        std::string name;  // "bone_pelvis.quat": the bone ("bone_pelvis") and the channel type
        float weight = 0;  // Q: name
        int type = kNone;
    };
    uint32_t revision = 0;              // RB: 15 on the disc (16 read too)
    std::vector<float> frames;          // RB rev >= 12: a float list after the header [use I]
    std::vector<Bone> bones;            // sorted by type
    std::array<uint32_t, 10> offs{};    // first bone of each type; offs[9] = bones.size()
    uint32_t compression = 0;           // 1 on the disc: quats s16 / 32767, rotations s16 / 1638.4 rad
    uint32_t count = 0;                 // samples
    int width = 0;                      // floats per sample: 3 per pos / scale bone, 4 per quat (x y z w), 1 per rotation
    std::vector<int> offset;            // per bone: its first float in a sample
    std::vector<float> values;          // count x width
    const float* sample(uint32_t i) const { return values.data() + size_t(i) * size_t(width); }
    // The bone part of a channel name: "bone_pelvis.quat" -> "bone_pelvis".
    static std::string boneOf(const std::string& channel);
    static int typeOf(const std::string& channel);  // 0x8215D520
};

// CharClipSamples v11 (0x82162C68) = CharClip v5 (0x821A0BF0) + three bone
// sets. Frames are beats at the authored tempo for beat clips; realtime
// clips run frames_per_sec frames a second.
class CharClipSamples : public Object {
public:
    // CharClip
    uint32_t clipRevision = 0;
    float startFrame = 0, endFrame = 0, framesPerSec = 30;
    uint32_t flags = 0;         // clip+0x24: kTempo*, kWalk*, kBand*... (config/gen/macros.dta)
    uint32_t playFlags = 0;     // clip+0x28: default blend 0xf | loop 0xf0 | time (realtime, beat align) 0xf600
    float blendWidth = 0;       // clip+0x30
    float range = 0;            // Q: name (rev > 3)
    bool relative = false;      // Q: name (rev > 4)
    std::string relativeTo;     // RB rev 9: an object name
    bool doNotCompress = false; // RB rev 9
    struct Transition {
        std::string dest;                             // the clip it leads to
        std::vector<std::pair<float, float>> nodes;   // (frame in this clip, frame in dest)
    };
    std::vector<Transition> transitions;
    std::string enterEvent, exitEvent;                // script text "{...}" or empty
    struct Event {
        float frame = 0;
        std::string script;                           // "{handle ($dude hit_snare)}"
    };
    std::vector<Event> events;
    // Bone sets: full (+0x7c) sampled over the clip, one (+0x15c) a single
    // static sample, third (+0x23c) deltas (no channels on the disc).
    CharBonesSamples full, one, third;

    float length() const { return endFrame - startFrame; }
};

// The reference pose of m9/f1/clips.py pose() (for --chartest's golden
// values, not the runtime): the 'one' set's sample 0 under the full set at
// t = (frame - start) / (end - start) clamped, lerped between the samples
// around t (n - 1); quats normalised. Channel name -> 3 / 4 / 1 floats.
std::map<std::string, std::vector<float>> referencePose(const CharClipSamples& clip, float frame);

// CharBone v3 (0x8215FDF0): a clip set's skeleton entry ("bone_x.trans").
class CharBone : public Object {
public:
    Trans trans;
    bool position = false, scale = false;  // Q: names
    uint32_t rotation = 0, deltaRotation = 9;  // channel types (9 none); Q: names
    std::string target;  // RB2 rev 5: a bone name [name I]
    float weight = 0;
};

// CharClipGroup v1 (0x821775A8): a named list of clips.
class CharClipGroup : public Object {
public:
    std::vector<std::string> clips;
    uint32_t flags = 0;  // 0, or 0xcdcdcdcd (uninitialised in the tool: ignore)
};

// CharClipFilter (0x82163F20): object header only.
class CharClipFilter : public Object {};

// The CharClipSet directory's own record (PreLoad 0x82167468: u32 16 +
// ObjectDir v17 PreLoad; PostLoad 0x82168E08: ObjectDir PostLoad, hdr, then
// these). Decoded from Directory::self by decodeClipSetDir (the per-clip
// entries need the directory's clip count).
struct CharClipSetData {
    bool decoded = false;
    std::string error;
    ObjectDirData objectDir;
    ObjectHeader header;          // header.type: guitarist / band / crowd / guitarist_strum / guitarist_ui / ""
    float blendWidth = 0;
    uint32_t playFlags = 0;       // default play flags
    uint32_t defaultFlags = 0;    // Q: name (rev >= 15)
    struct Entry {
        std::string name;
        uint32_t flags = 0;       // = the clip's flags [C data]
        uint32_t unknown = 0;     // Q: second u32 (open question 3)
    };
    std::vector<Entry> clips;
    bool moveSelf = false;
    struct Recenter {
        std::vector<std::string> targets, average;  // Q: names
        bool slide = false;                         // Q: name
    } recenter;
    std::string type;             // = header.type (rev >= 10)
    uint32_t typeVersion = 0;     // guitarist 15, band 4, crowd 1, guitarist_strum 1, guitarist_ui 2
};
// `self` is the CharClipSet milo's Directory::self; `clipCount` the number of
// CharClipSamples in the directory.
// A CharClipSet object of a character directory that proxies its clips
// (RB: male_drum.milo's male_drum_L-hand -> "anim/male_drum_l-hand.milo"):
// the proxy file of its record (CharClipSet PreLoad RB 0x82352AE8, the
// ObjectDir PreLoad's file); empty when the clips are stored inline.
std::string clipSetProxyFile(const Object& clipSetObject);
CharClipSetData decodeClipSetDir(const Object& self, size_t clipCount);

// ---- characters ---------------------------------------------------------

// Character v10 (PreLoad 0x82153CF8, PostLoad 0x82157678) and BandCharacter
// v1 (PreLoad 0x82126048, then Character's): a character directory. Its own
// record (char/<c>/ng/gen/<c>.milo) carries the RndDir data, LODs, shadow and
// the editor's CharacterTest block; a band slot in a venue's <v>_chars milo
// is a proxy (RndDir data only: placement, the proxy file
// "../../../char/<c>/og/<c>.milo", the environ).
class CharacterObj : public Object {
public:
    bool band = false;            // GH2's BandCharacter (none in RB)
    bool composite = false;       // RB's CompositeCharacter
    bool own = false;             // the directory's own record
    uint32_t compositeRev = 0;    // CompositeCharacter: 9 (RB1), 18 (RB2)
    uint32_t compositeFlags = 0;  // RB2 rev 18: the play flags [I]
    std::string compositeGender;  // RB2 rev 18: male / female
    ObjectDirData objectDir;
    RndDirData rnd;
    struct Lod {
        float screenSize = 0;     // 0x82156F50
        std::string group;        // ObjPtr<RndGroup>
    };
    std::vector<Lod> lods;        // own record only
    std::string shadow;           // ObjPtr<RndGroup> 0x82131680
    bool selfShadow = false;
    std::string sphereBase;       // ObjPtr<RndTransformable>
    std::array<float, 4> bounding{};  // RB rev 12: centre, radius
    // gd09 (spec 4.6): Character rev 15, P9Character rev 8's own fields.
    uint32_t charRev = 0;
    bool p9 = false;
    std::string p9Tempo, p9Era, p9Song, p9Venue, p9Waypoint, p9MicIk;
    struct Test {                 // CharacterTest v6 (0x8219B7E0), editor only
        std::string driver, clip1, clip2, teleportTo, showDistMap, sym6c;
        std::vector<std::string> walkPath;
        uint32_t transition = 0, internalTransition = 0, showFootsteps = 0, u74 = 0;
        bool cycleTransition = false, b69 = false, b6a = false, b6b = false, b70 = false, b71 = false;
        std::string sym80;  // RB rev 8
        float f84 = 0;
    } test;
};
// Decodes a Character / BandCharacter directory's own record (Directory::self
// of a char milo, which the milo parser keeps raw). Throws on malformed data.
std::unique_ptr<CharacterObj> decodeCharacterDir(const Object& self);

// CharDriver v5 (Load 0x8216A728, PreLoad 0x8216BE80, PostLoad 0x8216C800).
class CharDriver : public Object {
public:
    CharWeightable weightable;
    std::string bones;            // ObjPtr<CharBones>: the servo it writes ("bone.servo")
    std::string clips;            // FilePath of the CharClipSet ("../../anims/alterna1_main.milo")
    std::string clipsObject;      // RB: the clips' object name when `clips` is empty
    uint32_t apply = 0;           // RB rev 7: a u32 where GH2 had the +0x55 bool (chr::ClipDriver::Apply)
    bool realign = false;         // rev >= 2 (+0x54); TRUE only on metal_drummer main.drv
    std::string starvedClip;      // PostLoad rev >= 4: ObjPtr<CharClip> (Q: name)
};

// CharDriverMidi v3 (0x82184AB0 / Pre 0x82185590 / Post 0x82185600).
class CharDriverMidi : public CharDriver {
public:
    std::string inactiveClip;     // ObjPtr<CharClip> (Q: name; set_inactive_clip)
    std::string parser;           // RB2 rev 4: the MIDI parser (drums_kick, eq_bass_parser) [C data]
    // gd09 rev 6 (r5 spec 1.5): the flag parser and the blend override
    // (1.0 on the drum dmidis, 0.75 on the strum ones) [C data].
    std::string flagParser;
    float blendOverridePct = 1;
};

// CharIKHand v5 (0x82174470).
class CharIKHand : public Object {
public:
    CharWeightable weightable;
    std::string hand, finger;     // ObjPtr<Trans>
    std::vector<std::string> targets;
    // docs/spec/gd09_char_ik.md section 1 [C names]: scalable = the arm
    // lengths measured every poll.
    bool orient = false, stretch = false, scalable = false, moveElbow = true;
    float elbowSwing = 0;  // rev 6: radians the elbow may swing about the upper arm (fret.ikhand 0.7)
    // rev 8: always_ik_elbow, constrain_wrist, wrist_radians (strum.ikhand 0 / 1 / 0.5).
    bool alwaysIkElbow = false, constrainWrist = false;
    float wristRadians = 0;
};

// gd09 CharIKFoot 5 (r5 spec 1.6): a CharIKHand 10 record, then three fields.
class CharIKFoot : public Object {
public:
    CharIKHand hand;  // its CharIKHand record (header, weightable, hand ... wrist)
    std::string other, data;
    uint32_t dataIndex = 0;
};

// CharIKMidi v4 (0x82184950).
class CharIKMidi : public Object {
public:
    std::string bone;             // ObjPtr<Trans> ("bone_fret.mesh")
    // rev 5 (char IK spec 6.1): the weightable whose weight the blend sets
    // (fret.ikmidi: fret_add.drv) and its ceiling (1.0).
    std::string animBlendWeightable;
    float animBlendMax = 1;
};

// CharHair v2 (0x8217FAF0).
class CharHair : public Object {
public:
    std::array<float, 8> params{};  // stiffness, torsion, inertia, gravity, weight, friction, min_slack, max_slack (RB rev 9)
    struct Point {
        std::array<float, 3> pos{};
        std::string bone;
        float length = 0;
        float radius = 0;  // RB rev 9
        int type = 0;  // the collision: 0 plane, 1 / 2 outside / inside a sphere, 3 / 4 outside / inside a cylinder
        std::string collide;
        float f60 = 0, f64 = 0;
        std::array<float, 3> restPos{};  // gd09 rev 10 (r5 spec 1.1): in the root's parent space
        bool hasRestPos = false;
    };
    struct Strand {
        std::string root;
        float angle = 0;
        std::vector<Point> points;
        std::array<float, 9> baseMat{}, baseMat2{};
        uint32_t hookupFlags = 0;  // RB rev 9
    };
    std::vector<Strand> strands;
    bool simulate = false;
    uint32_t rev = 0;
    std::string wind;  // gd09 rev 11: a Wind object (world.wind), empty: world.wind [C script]
};

// CharLookAt v3 (0x8216EBB0).
class CharLookAt : public Object {
public:
    CharWeightable weightable;
    std::string source, pivot, dest;
    std::array<float, 8> values{};  // Q: half_time, min/max yaw, min/max pitch, then 3 more
    bool allowRoll = false;         // Q: name
    // gd09 rev 4 / 5 (r5 spec 1.3) [Q meaning of the rev 4 fields].
    bool flag4 = false;
    float value4a = 0, value4b = 0;
    float sourceRadius = 0;
};

// CharEyes v4 (0x82172708).
class CharEyes : public Object {
public:
    CharWeightable weightable;      // RB rev 7
    std::vector<std::string> eyes;  // CharLookAt names
    std::vector<std::string> upperLids, lowerLids;  // RB rev 7: per eye
    std::string faceServo;          // RB rev 7
    std::string rightLid;  // the right eyelid bone (char_objects.dta right_lid): blinks retarget the eyes (0x82170BA8)
    std::vector<std::pair<std::string, uint32_t>> interests;  // none on the disc
    // gd09 rev 17 (r5 spec 1.2).
    std::string cameraWeight, viewDirection, headLookat;
    uint32_t defaultInterestCategories = 0;
    float maxExtrapolation = 0, maxLookAngleDeg = 0;
    // upper_lid_up, upper_lid_down, lower_lid_up_a, lower_lid_up_b, lower_lid_down_a, lower_lid_down_b [I names]
    std::array<float, 6> lid{};
    float p9a = 0, p9b = 0;
    bool p9flag = false;
};

// gd09 r5 spec 1.6: classes the scene test had untyped [C layouts].
class CharInterest : public Object {
public:
    Trans trans;
    float maxViewAngle = 0, priority = 0, minLookTime = 0, maxLookTime = 0, refractoryPeriod = 0;
    std::string dartRulesetOverride;
    uint32_t categoryFlags = 0;
    bool overridesMinTargetDist = false;
    float minTargetDistOverride = 0;
};
class CharFaceServo : public Object {
public:
    std::string clips, blinkLeft, blinkRight, blinkLeft2, blinkRight2;
};
class CharLipSyncDriver : public Object {
public:
    CharWeightable weightable;
    std::string bones, clips, lipsync, testClip;
    float testWeight = 0;
    std::string overrideClip, overrideOptions;
    bool applyOverrideAdditively = false;
    float overrideWeight = 0;
};
class CharEyeDartRuleset : public Object {
public:
    float minRadius = 0, maxRadius = 0, onTargetAngleThresh = 0;
    uint32_t minDarts = 0, maxDarts = 0;
    float minSecsBetweenDarts = 0, maxSecsBetweenDarts = 0, minSecsBetweenSequences = 0, maxSecsBetweenSequences = 0;
    bool scaleWithDistance = false;
    float referenceDistance = 0;
};
class CharIKHead : public Object {
public:
    CharWeightable weightable;
    std::string head, spine, mouth, target;
    float targetRadius = 0, headMatWeight = 0;  // [Q name of the second]
    std::string offset;
    std::array<float, 3> offsetScale{};
};
class CharSleeve : public Object {
public:
    std::string sleeve, topSleeve;
    float inertia = 0, gravity = 0, stiffness = 0, range = 0, negLength = 0, posLength = 0;
};
class Wind : public Object {
public:
    std::array<float, 3> prevailing{}, random{};
    float timeLoop = 0, spaceLoop = 0;
};

// CharWeightSetter v3 (0x8218DFC0).
class CharWeightSetter : public Object {
public:
    CharWeightable weightable;
    std::string driver;             // ObjPtr<CharDriver>
    uint32_t flags = 0;             // kGuitarLeftIK 0x400000 / kGuitarRightIK 0x800000
    bool invert = false;            // GH2 only
    float offset = 0, scale = 1, baseWeight = 0, beatsPerWeight = 0;  // RB rev 5
    std::string sourceWeight, capWeight;  // RB2 rev 7 (C41): read in place of a driver / scales the result [I]
};

// CharUpperTwist v1 (0x82182C00).
class CharUpperTwist : public Object {
public:
    std::string upperArm, twist1, twist2;
};

// CharForeTwist v1 (0x82182018).
class CharForeTwist : public Object {
public:
    float offset = 0;               // degrees (+-90)
    std::string hand, twist2;
    float lengthScale = 1;          // RB rev 2
};

// Rock Band's other small character helpers (RB Load addresses in
// docs/formats.md "Characters") [C layouts; names from their property tables].
class CharNeckTwist : public Object {
public:
    std::string head, twist;
};
class CharTransCopy : public Object {
public:
    std::string src, dest;
};
class CharIKScale : public Object {
public:
    CharWeightable weightable;
    std::string dest;
    float scale = 1;
    // RB2 rev 3 [C data layout; meaning Q]: a bone list (the ankles), a bool, two floats.
    std::vector<std::string> bones;
    bool flag = false;
    float f0 = 0, f1 = 0;
};
class CharGuitarString : public Object {
public:
    std::string nut, bridge, bend, target;
};
class CharBonesBlender : public Object {
public:
    std::string dest;
};
class CharPollGroup : public Object {
public:
    std::vector<std::string> polls;
};
class CharCollide : public Object {
public:
    Trans trans;
    uint32_t shape = 0, flags = 0;
    float radius = 0, length = 0;
    float lengthStart = 0, radius2 = 0;  // RB2 rev 5 (C44): the capsule's start along x, its second radius
};
class CharCuff : public Object {
public:
    Trans trans;
    std::array<float, 3> radius{}, offset{};
    float outerRadius = 0, eccentricity = 0;
    bool openEnd = false;
    std::string bone, category;
};
class CharMeshHide : public Object {
public:
    uint32_t flags = 0;
    std::vector<std::pair<std::string, uint32_t>> hides;  // drawable, flags
};
// OutfitConfig v3 and ColorPalette v1: the creator's colour choices.
class OutfitConfig : public Object {
public:
    struct MatEntry {
        std::string mat, primaryPalette, secondaryPalette;
        std::vector<std::string> textures;
    };
    struct Color {
        uint32_t index = 0;
        std::vector<MatEntry> mats;
    };
    std::vector<Color> colors;
};
class ColorPalette : public Object {
public:
    std::vector<std::array<float, 4>> colors;
};

// CharServoBone v1 (0x82188870) and CharWalk v1 (0x82189F80): header only.
class CharServoBone : public Object {};
class CharWalk : public Object {};

// CharPosConstraint v2 (0x82179178).
class CharPosConstraint : public Object {
public:
    std::vector<std::string> targets;
    std::string src;
    std::array<float, 3> boxMin{}, boxMax{};
};

// CharIKRod v2 (0x821806F8).
class CharIKRod : public Object {
public:
    std::string leftEnd, rightEnd;
    float destPos = 0;
    std::string sideAxis;           // Q: name
    bool vertical = false;
    std::string dest;
    std::array<float, 12> xfm{};
};

// OutfitLoader v2 (PreLoad 0x8215B528, Load 0x82157CC8).
class OutfitLoader : public Object {
public:
    std::string path;               // base folder ("../../../ng")
    struct Category {
        uint8_t current = 0, next = 0;
        std::string name;
        std::vector<std::pair<uint8_t, uint8_t>> items;
    };
    std::vector<Category> categories;
};

// FaceFxLipSyncServo v5 (Load 0x8218E378, PreLoad 0x8218FAF0, PostLoad 0x82192470).
class FaceFxLipSyncServo : public Object {
public:
    CharWeightable weightable;
    std::string faceGraph;          // ".fac" path
    std::string visemeSet;          // viseme CharClipSet path
    struct Entry {
        std::string object;
        uint32_t axis = 0;
        std::string node;
    };
    std::vector<Entry> entries;
};

// Classes decoded here (objects.cpp asks before its own table).
bool isCharClass(const std::string& cls);
std::unique_ptr<Object> makeCharObject(const std::string& cls);
// Decodes `o` (cls set, version read) from record[pos] (after the version);
// advances pos. Throws on malformed data.
void readCharObject(Object& o, const Bytes& record, size_t& pos);

}  // namespace scene
