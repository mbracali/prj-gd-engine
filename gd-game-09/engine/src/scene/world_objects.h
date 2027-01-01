// SPDX-License-Identifier: LicenseRef-GDE-PolyForm-NC-1.0.0-plus-terms
// Guitar Dream Engine, https://github.com/mbracali/prj-gd-engine. See LICENSE and LICENSE-ADDITIONAL-TERMS.md.
#pragma once

#include <array>
#include <cstdint>
#include <memory>
#include <string>
#include <utility>
#include <vector>

#include "data/bytes.h"
#include "scene/objects.h"

// GH2's venue classes (world/ milos), as their Load routines in the Xbox 360
// executable read them (gd-game-09/ghidra/analysis; each Load found through the
// class's RTTI type descriptor -> vtable, Hmx::Object sub-vtable slot 9).
// Every record of every class on the disc decodes exactly to its end marker
// (--scenetest). Field names come from each class's SyncProperty strings;
// "Q:" marks names that are still guesses. The WorldDir directory record is
// decoded with the other directories (objects.h, DirObj::world).

namespace scene {

// An object reference a CamShot keyframe aims at: u32 (a small revision,
// < 0x1c), the object (ObjPtr name @ 0x8213dfe8) and a subpart symbol
// (a bone, @ 0x82359638), e.g. (guitarist0, bone_spine2.mesh).
struct CamTarget {
    uint32_t rev = 0;
    std::string object, subpart;
};

// CamShot v27 (Load @ 0x8222de20): a camera shot of the venue's director.
// Frames run at 30 a second. The object header's type is "band" and its
// properties are the director's flags (camshot.dta: distance, facing, solo,
// special, walk_ok, starpower_ok, postprocess, next_shot...).
class CamShot : public Object {
public:
    struct Keyframe {
        float duration = 0;      // frames held
        float blend = 0;         // frames blending in from the previous keyframe (or camera)
        float blendEase = 0;     // ease power of that blend
        float fieldOfView = 0;   // radians
        Xfm xfm;                 // the camera (world, or under `parent`)
        std::array<float, 2> screenOffset{};  // where the target is framed
        float blurDepth = 0, maxBlur = 0, focusBlurMultiplier = 0;  // depth of field
        float minBlur = 0;  // RB
        std::vector<CamTarget> targets;
        CamTarget focalTarget;   // +0xec (Q: order of focal / parent from the field offsets)
        CamTarget parent;        // +0x9c: the keyframe moves with it
        bool useParentRotation = false;
        float shakeNoiseAmp = 0, shakeNoiseFreq = 0;
        std::array<float, 2> shakeMaxAngle{};
        float zoomFov = 0;
    };
    Animatable anim;
    std::vector<Keyframe> keyframes;
    bool looping = false;
    float pathEase = 1;
    float nearPlane = 1, farPlane = 1000;
    bool useDepthOfField = false;
    float filter = 0;         // the parent's low-pass
    float clampHeight = -1;   // Q: meaning
    std::string path;         // a TransAnim the camera follows
    float fadeTime = 0;       // Q: meaning
    std::string category;     // INTRO, flr_near_lft, SOLO_FAR...
    float selectionWeight = 1;
    std::vector<std::pair<uint32_t, uint32_t>> crowd3d;  // Q: 3D crowd entries
    uint32_t unused = 0;      // read (rev >= 8) and dropped
    std::vector<std::string> hideList;  // objects hidden while the shot runs
    std::string crowd;        // the WorldCrowd it shows
    std::string glowSpot;     // Q: a spotlight
    // RB (CamShot rev 36) [C order]:
    int loopKeyframe = 0, platformOnly = 0, crowdRotate = 0;
    std::vector<std::string> showList, drawOverrides, postProcOverrides;
    bool ps3PerPixel = false;
    std::string easeAnim;   // Beatles rev 42: the PropAnim easing path_frame [I]
    uint32_t bcsFlags = 0;  // RB2 BandCamShot rev 18: kValid* / kBCSB* flags (0: none read)
    // gd09 CamShot rev 42 (spec 4.1): the shot flags (configuration bits
    // 0-10, facing 4096..32768, dream 65536..262144), sync_anim, crowds.
    uint32_t p9Flags = 0;
    bool hasP9Flags = false;
    struct P9Crowd {
        std::string crowd;
        uint32_t a = 0, b = 0;
        std::vector<std::pair<uint32_t, uint32_t>> entries;
    };
    std::vector<P9Crowd> p9Crowds;

    // The length in frames: every keyframe's duration and blend.
    float lengthFrames() const;
    // A director flag from the header's properties (camshot.dta), e.g.
    // flag("facing") -> "left"; empty when absent.
    std::string flag(const std::string& key) const;
};

// RB's BandCamShot v14 (RB 0x822D9640): a CamShot and the band's targets.
class BandCamShot : public CamShot {
public:
    struct Target {
        std::string target, anim, forwardEvent, targetIk, worldIk, worldProp, targetProp, envOverride;
        bool teleport = false, returns = false, freeze = false, selfShadow = false, spotCutout = false, floorShadow = false;
        Xfm to;
        float freezeDelay = 0, fastForward = 0;
    };
    std::vector<Target> bandTargets;
    std::string nextShot;
    float zeroTime = 0;
    // Rock Band 2 (rev 18): (frame, trigger) pairs and two more triggers
    // (rendered_guitar.trig, intro_labels.trig ...) [C data; when they fire Q].
    std::vector<std::pair<float, std::string>> triggers;
    std::string trigger1, trigger2;
    // gd09 BandCamShot rev 27 (spec 4.2).
    uint32_t minTime = 0, maxTime = 0;
    std::vector<std::string> nextShots;
    float crowdAudioVolume = 0;
    bool resetEventAtStart = false;
};

// LightPreset v9 (Load @ 0x82243660): a lighting look, keyframes of every
// spotlight, environment and light of its lists.
class LightPreset : public Object {
public:
    struct SpotEntry {
        float intensity = 0;
        std::array<float, 4> rotation{};  // quaternion
        std::array<float, 4> color{};
        std::string target, subpart;
        bool flare = false;
    };
    struct EnvEntry {
        std::array<float, 4> ambient{};
        bool fogEnable = false;
        float fogStart = 0, fogEnd = 0;
        std::array<float, 4> fogColor{};
    };
    struct LightEntry {
        std::array<float, 4> rotation{};  // quaternion
        std::array<float, 3> position{};
        std::array<float, 4> color{};
        float range = 0;
        float falloff = 0;  // Q: name
    };
    struct Keyframe {
        float duration = 0, fadeOut = 0;  // frames (rate 1: 480 a beat; 0: 30 a second)
        std::vector<SpotEntry> spots;     // per `spotlights` (RB: subpart = the flare name)
        std::vector<EnvEntry> environs;   // per `environs`
        std::vector<LightEntry> lights;   // per `lights`
        std::string description;
        std::vector<std::array<float, 3>> drawers;  // per the preset's spotlightDrawers: total, base_intensity, smoke_intensity
        std::array<float, 9> extra{};     // RB rev 13: nine f32 after the drawers [names I]
    };
    Animatable anim;
    std::vector<Keyframe> keyframes;
    std::vector<std::string> spotlights, environs, lights;
    bool looping = false;
    std::string category;   // INTRO, VERSE, CHORUS...
    std::vector<std::string> adjectives;  // blackout strobe flare...
    std::string trigger;
    float fadeIn = 0;       // in 480ths of a beat
    int minExcitement = 0, maxExcitement = 0;
    bool manual = false, locked = false;
    int platformOnly = 0;                        // RB rev 13
    std::vector<std::string> spotlightDrawers;   // RB rev 13
};

// Spotlight v25 (Load @ 0x82238098): a stage light with its beam, floor
// spot, flare and lens.
class Spotlight : public Object {
public:
    Draw draw;
    Trans trans;
    float spotScale = 0, spotHeight = 0;
    struct Beam {
        bool isCone = false;
        float length = 0, bottomRadius = 0, topRadius = 0;
        float topSideBorder = 0, bottomSideBorder = 0, bottomBorder = 0;
        std::string material;
        float offset = 0;
        std::array<float, 2> angleOffset{};
        float brighten = 0;
        std::string xsection;
        float expand = 0;
        int shape = 0;  // RB
        std::vector<std::string> cutouts;
    } beam;
    std::string lightCan, target, spotTarget;  // spotTarget: RB
    float lightCanOffset = 0;
    bool lightCanSort = false;  // RB
    std::array<float, 4> color{};
    float intensity = 0;
    std::string spotMaterial;
    float dampingConstant = 0;
    std::string targetSubpart;
    std::string flareMaterial;
    std::array<float, 2> flareSize{}, flareRange{};
    uint32_t flareSteps = 0;
    float flareOffset = 0;
    bool flareEnabled = false;
    bool flareVisibilityTest = false;  // stored inverted (Q)
    float lensSize = 0, lensOffset = 0;
    std::string lensMaterial;
    std::vector<std::string> additionalObjects, slaves;  // slaves: RB
    bool targetShadow = false, animateFromPreset = false;
    bool animatePositionFromPreset = false;  // RB
    std::string colorOwner;                   // RB
};

// WorldCrowd v6 (Load @ 0x8224a090): the audience, archetype characters
// placed over a mesh. Its object header comes last, not first.
class WorldCrowd : public Object {
public:
    Draw draw;
    std::string placementMesh;
    uint32_t num = 0;
    bool rotate = false;
    struct Character {
        std::string character;  // archetype milo, e.g. char/crowd/og/crowd_male01.milo
        float height = 0, density = 0, radius = 0;
        std::vector<Xfm> placements;
    };
    std::vector<Character> characters;
    float unknown = 0;  // GH2: f32 before show_3d_only
    bool show3dOnly = false;
    std::string environName;  // RB rev 8 (never "environ": a MinGW macro)
    int lod = 0;          // RB rev 8 [name I]
    // gd09 rev 10 (spec 4.9): environ_3d and 4 floats per placement [Q: per-instance variation].
    std::string environ3d;
    std::vector<std::vector<std::array<float, 4>>> placementExtra;  // per character, per placement
};

// gd09 P9WaypointConfiguration rev 11 (spec 4.10) [C: 22/22]: per object
// (members, mics) a transform and an enabled byte per configuration slot
// (slot i = configuration bit i), and a trigger per slot.
class P9WaypointConfiguration : public Object {
public:
    uint32_t configuration = 0;  // the default bit
    struct Entry {
        std::string object;
        std::vector<std::pair<Xfm, bool>> slots;
    };
    std::vector<Entry> entries;
    std::vector<std::string> triggers;
};

// EventTrigger v10 (Load @ 0x8225d708): what a venue event (hit_p0_fret1,
// chorus, game_won...) starts.
class EventTrigger : public Object {
public:
    struct AnimEntry {
        std::string anim;
        float blend = 0;
        bool wait = false;   // Q: u8 / f32 order
        float delay = 0;
        bool enable = false; // the filter below is used
        uint32_t rate = 0;
        float start = 0, end = 0, scale = 1;
        std::string type;    // range / loop / shuttle
        float period = 0;
    };
    std::vector<std::string> triggerEvents;
    std::vector<AnimEntry> anims;
    std::vector<std::string> sounds, shows;
    std::vector<std::pair<std::string, float>> hideDelays;  // object, delay (seconds)
    std::vector<std::string> enableEvents, disableEvents, waitForEvents;
    std::string nextRandom;
    std::vector<std::pair<std::string, std::string>> proxyCalls;  // proxy dir, message
    std::vector<std::string> proxyEvents;  // RB: each proxy call's event (gem_smasher's hit.trig: break.trig)
};

// EventAnim v0 (RB; SetFrame RB 0x822CE3A0, EndFrame 0x822CE390) [C]: keys
// of (frame, (proxy, trigger) pairs); SetFrame(f) fires every trigger of
// the keys from the last frame set up to f (key frame >= last and <= f),
// in key order, then keeps f as the last; EndFrame is the last key's frame.
// The record (header, Animatable, keys: f32 frame, u32 n, n x (proxy,
// trigger) strings) [C data: every record on the disc ends at its marker].
// The win sequences' BandCamShots play them (band_objects.dta start_shot:
// {[play_anim] animate}).
class EventAnim : public Object {
public:
    struct Key {
        float frame = 0;
        std::vector<std::pair<std::string, std::string>> events;  // proxy, trigger
    };
    Animatable anim;
    std::vector<Key> keys;
};

// RndPostProc rev 18 (Load RB 0x82190F08, names and offsets from
// SyncProperty 0x8218FC00) [C]: a shot's bloom, colour transform, flicker,
// film grain and frame rate (render/post_fx.h).
class PostProc : public Object {
public:
    std::array<float, 4> bloomColor{};  // +0x2c rgb, +0x38 bloom_alpha
    float bloomThreshold = 0;           // +0x3c
    float bloomSize = 0;                // +0x40
    float bloomIntensity = 0;           // +0x44
    std::string luminanceMap;           // +0x48
    std::array<float, 12> colorXfm{};   // the ColorXfm's matrix (+0xa8)
    float hue = 0, saturation = 0, lightness = 0, contrast = 0, brightness = 0;  // its inputs
    std::array<std::array<float, 4>, 4> levels{};  // in_lo, in_hi, out_lo, out_hi
    std::array<float, 2> flickerIntensity{}, flickerSecs{};  // +0xf4 intensity, +0xfc secs_range
    std::array<float, 2> noiseBaseScale{};  // +0x118
    float noiseTopScale = 0;                // +0x120 (no property name)
    float noiseIntensity = 0;               // +0x124
    bool noiseStationary = false;           // +0x128
    std::string noiseMap;                   // +0x12c
    float trailThreshold = 0, trailDuration = 0;  // +0x138 threshold, +0x13c duration
    float emulateFps = 0;                   // +0x150
    float posterLevels = 0, posterMin = 0;  // +0xe8 num_levels, +0xec min_intensity
    float mirror = 0;                       // +0xf0
    float distortionScale = 0;              // +0x15c
    // RB2 rev 20's tail (docs/spec/gd09_postproc_fx.md section 1) [C]:
    // distortion_scale (above), hall_of_time_rate, hall_of_time_color (rgba),
    // hall_of_time_mix, then the byte hall_of_time_solid.
    float hallRate = 0;
    std::array<float, 4> hallColor{};
    float hallMix = 0;
    bool hallSolid = false;
    // The raw tail as stored (dumps): the 7 floats and the byte.
    std::array<float, 7> rev20Tail{};
    bool rev20Flag = false;
    // The Beatles' rev 30 (card C2): names and values read, not applied [I/Q].
    std::string gradientMap, refractionMap;
    std::array<float, 4> gradient{};
    std::array<float, 14> rev30Tail{};
    // gd09 spec 4.3 (rev 30 in save order) [C]: the named fields.
    float kaleidoComplexity = 0, kaleidoSize = 0, kaleidoAngle = 0, kaleidoRadius = 0;
    bool kaleidoFlipUVs = false;
    float motionBlurBlend = 0;
    std::array<float, 4> motionBlurWeight{};
    float gradientOpacity = 0, gradientIndex = 0, gradientStart = 0, gradientEnd = 0;
    float refractDist = 0, refractAngle = 0, chromaticAberration = 0;
    std::array<float, 2> refractScale{}, refractPanning{}, refractVelocity{};
    std::array<float, 4> vignetteColor{};
    float vignetteIntensity = 0;
    // Set when a property write (a venue PropAnim key on hue, saturation,
    // lightness, contrast, brightness or a levels colour) rebuilt colorXfm
    // from the parameters (rebuildColorXfm); the transform then stays on.
    bool xfmRebuilt = false;
};

// RndPostProc's ColorXfm rebuild on a property set (docs/spec/
// gd09_postproc_fx.md section 3, rev 2) [C]: identity, then hue,
// saturation, lightness, contrast, brightness and the levels, into
// colorXfm (rows per output channel, then the 3 offsets); sets xfmRebuilt.
void rebuildColorXfm(PostProc& p);
// The rebuild itself (docs/spec/gd09_r14_dreamscape_rules.md section 3),
// shared with the Environ's colour adjust: A per output channel (rows, out
// = A v + t); the disc stores A transposed (per input channel), then t.
void buildColorXfm(float hue, float saturation, float lightness, float contrast, float brightness, const std::array<float, 4>& inLo,
                   const std::array<float, 4>& inHi, const std::array<float, 4>& outLo, const std::array<float, 4>& outHi, std::array<float, 9>& A,
                   std::array<float, 3>& t);

// RndFlare v4 (Load @ 0x8220ddb8): a lens flare sprite.
class Flare : public Object {
public:
    Trans trans;
    Draw draw;
    std::string mat;
    std::array<float, 2> size{}, range{};
    uint32_t steps = 0;
};

// RndLightAnim v2 (Load @ 0x82205cc0): a light's colour over time.
class LightAnim : public Object {
public:
    Animatable anim;
    std::string light, keysOwner;
    std::vector<Key<4>> colorKeys;
};

// RndEnvAnim v4 (Load @ 0x8221fbe0): an environment's ambient and fog over time.
class EnvAnim : public Object {
public:
    Animatable anim;
    std::string environName, keysOwner;
    std::vector<Key<4>> ambientKeys, fogColorKeys;
    std::vector<Key<2>> fogRangeKeys;  // (start, end)
};

// RndCamAnim v2 (Load @ 0x82206b78): field-of-view keys (the two on the
// disc have none; not played).
class CamAnim : public Object {
public:
    Animatable anim;
    std::string cam, keysOwner;
    std::vector<Key<1>> fovKeys;
};

// RndSet v0 (Load @ 0x8221b188): a named list of objects.
class SetObj : public Object {
public:
    std::vector<std::string> objects;
};

// RndCubeTex v1 (PreLoad @ 0x822092e0, PostLoad @ 0x82209618): six faces
// (right, left, top, bottom, front, back = +x -x +y -y +z -z), stored inline.
class CubeTex : public Object {
public:
    uint32_t faceSize = 0, bpp = 0;
    std::array<std::string, 6> files;
    bool inlineBitmaps = false;
    std::array<Bitmap, 6> faces;
};

// Waypoint v3 (Load @ 0x82197a38): a spot the band walks to.
class Waypoint : public Object {
public:
    Draw draw;
    Trans trans;
    uint32_t flags = 0;
    std::vector<std::string> connections;
    float radius = 0;
    std::array<float, 2> unknown{};  // Q: two f32
};

// Classes decoded here (objects.cpp asks before its own table).
bool isWorldClass(const std::string& cls);
std::unique_ptr<Object> makeWorldObject(const std::string& cls);
// Decodes `o` (cls set, version read) from record[pos] (after the version);
// advances pos. Throws on malformed data.
void readWorldObject(Object& o, const Bytes& record, size_t& pos);

}  // namespace scene
