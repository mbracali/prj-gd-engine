// SPDX-License-Identifier: LicenseRef-GDE-PolyForm-NC-1.0.0-plus-terms
// Guitar Dream Engine, https://github.com/mbracali/prj-gd-engine. See LICENSE and LICENSE-ADDITIONAL-TERMS.md.
#pragma once

#include <cstdint>
#include <functional>
#include <map>
#include <string>
#include <vector>

#include "data/bytes.h"
#include "render/rb_prop_anim.h"

class GameData;
class Venue;
namespace scene {
class BandCamShot;
class CamShot;
class Directory;
class EventTrigger;
class Environ;
class Object;
class Milo;
class PostProc;
class P9WaypointConfiguration;
}  // namespace scene

// The Beatles: Rock Band's venue pick and camera direction in gameplay
// (docs/spec/gd09_r4_venue_band.md sections 2 and 3).
namespace p9 {

// P9SongPref rev 20 (spec 3.1) [C: 45/45].
struct SongPref {
    std::string venue;
    std::vector<std::string> minivenues, scenes;
    std::vector<std::pair<std::string, std::vector<std::string>>> sceneGroups;
    std::string dreamscapeOutfit, studioOutfit;
    std::vector<std::string> instruments[4];  // george john paul ringo
    std::string tempo, songClips, dreamscapeFont;
    std::string amps[3], mixer;
    uint32_t dreamscapeCamera = 0;
    std::string lyricPart;
};
bool readSongPref(const Bytes& record, SongPref& out);

// The song's milo (songs/<id>/gen/<id>.milo_xbox) path, "" if not on the disc.
std::string songMiloPath(const GameData& data, const std::string& songId);
// The historical venues and "dreamscape" / "blank" (spec 2.1).
bool isVenue(const std::string& v);
bool isHistorical(const std::string& v);
// The configuration macro's bit (kP9JohnPaul 1 .. kP9RingoSolo 1024; spec 3.5), 0 if unknown.
uint32_t configurationBit(const std::string& macro);

// The milos a song's world loads (spec 2.2 / 2.3), in load order: the venue
// queue (historical: <v>; dreamscape: greenscreendir, then the minivenues),
// the scene queue (dreamscape scenes), then world/shared/chars.milo. Paths
// are archive paths of existing files.
struct WorldPlan {
    std::string venue;  // pick_venue
    std::vector<std::string> venues, scenes;  // directory names (queue order)
    std::vector<std::string> paths;           // archive paths, venue dirs first
};
WorldPlan planWorld(const GameData& data, const SongPref& pref, const std::string& venueOverride = {});

// The P9Director on the song clock (spec 3.3 - 3.7).
class Director {
public:
    Director(const Venue& venue, const scene::Milo* songMilo, const SongPref& pref, const WorldPlan& plan);

    bool active() const { return !sets_.empty(); }
    // Each frame: frame = max(1e-6, songSeconds * 30).
    void update(double songSeconds);
    // The shot to cut to (once), or nullptr.
    const scene::CamShot* takeShot();
    // The camera manager's shot ended (its duration). gd09 C16 (r9 4.2): only
    // INTRO_VENUE re-picks and OUTRO_MULTI re-picks OUTRO_MULTI; every other
    // category holds its last keyframe. GD09_P9SHOTOVER_LEGACY=1: always re-pick.
    void shotOver(const scene::CamShot& s);
    // gd09 C16 (r9 0 / 1.2): the start trigger of the dir that became current
    // (custom_start_trigger for venue-type dirs, else ns_start.trig) and the
    // previous one to reset; pending until the App fires it on the world.
    // gd09 C23 (docs/spec/gd09_r15_postproc_blend_triggers.md 4.2): when set
    // (the App, once its world exists; returns false without one), the start
    // trigger fires at once as the dir becomes current, inside the
    // scenetrigger apply and before the scenetrigger's own trigger; a start
    // still pending (the initial dir) fires at the top of the next update.
    // GD09_STARTTRIGORDER_LEGACY=1: pending until the App takes it after update.
    std::function<bool(const scene::EventTrigger* fire, const scene::EventTrigger* reset)> onStartTrigger;
    bool takeStartTrigger(const scene::EventTrigger*& fire, const scene::EventTrigger*& reset) {
        if (!startPending_) return false;
        startPending_ = false, fire = startTrig_, reset = startReset_, startReset_ = nullptr;
        return true;
    }
    // An EventTrigger `name` in `dir`, its inline sub-dirs and the sub-files it
    // loaded (r9 1.2 lookup scope), never the cross-milo linked set; or null.
    const scene::EventTrigger* findTrig(const scene::Directory* dir, const std::string& name) const;
    // The objects of `dir` and its sub-files (no linked dirs), or null.
    scene::Object* findLocal(const scene::Directory* dir, const std::string& name) const;
    void setCurrentShot(const scene::CamShot* s) { current_ = s; }

    // Post-processing (spec 3.7, priority 3): the song.anim keyset's
    // previous and next PostProc and the fraction between them.
    const scene::PostProc* ppFrom() const { return ppFrom_; }
    const scene::PostProc* ppTo() const { return ppTo_; }
    float ppT() const { return ppT_; }
    // gd09 C23 (r15 section 2) [C]: the working PostProc's bloom threshold.
    // At song start film_16mm.pp's (the PostProc the director copies on its
    // reset, 3 on the disc); the key blend never writes it, only a full copy
    // (a forced PostProc at full blend, the shot's override) does, and the
    // new value then stays. Negative: film_16mm.pp was not found.
    float ppThreshold() const { return ppThreshold_; }
    void setPpThreshold(float t) { ppThreshold_ = t; }

    // The directory shots are drawn from (the current venue / minivenue / scene).
    const scene::Directory* currentDir() const { return currentDir_; }
    std::string currentDirName() const;
    // The draw filter: true when `d` (a part's root) draws now (spec 2.4).
    bool drawsPart(const scene::Directory* d) const;
    uint32_t configuration() const { return config_; }
    const std::string& category() const { return category_; }
    int cuts() const { return cuts_; }
    // The world objects the waypoint configuration placed and their visibility (spec 4.10).
    const scene::P9WaypointConfiguration* waypoints() const { return waypoints_; }
    // Bumped when the current dir or the configuration changes (re-place the band).
    int placement() const { return placement_; }
    int placedApplied = -1;  // the App's last applied placement
    // The waypoint slot of the current configuration (its bit index; the default when none set).
    int slot() const;

    // gd09 r5 spec 2.4: the other song.anim keys (body_<m>, hist_clip_<m>,
    // face_clip_<m>, face_weight_<m>, lookat_<m>, sing_<m>, attention_<m>,
    // dream_outfit): symbol / object keys once when their key changes, float
    // keys every frame with the value between the keys. GD09_P9KEYS_LEGACY=1: not sent.
    std::function<void(const std::string& prop, const std::string& sym, float value)> onKey;
    // r5 spec 6.1: the scene trigger to fire (`<trigger>.trig` in `dir`) and
    // the previous one to reset; the App fires them on the world.
    std::function<void(const scene::Directory* dir, const std::string& trig, const std::string& resetTrig, const scene::Directory* resetDir)> onTrigger;
    // r5 spec 8: set_force_postproc pp rate; the forced PostProc and its blend.
    void setForcePostProc(const scene::PostProc* pp, float rate) { force_ = pp, forceBlend_ = 0, forceRate_ = rate; }
    const scene::PostProc* forcePostProc() const { return force_; }
    float forceBlend() const { return forceBlend_; }
    // r5 spec 8: postproc_interp from the scripts (overrides song.anim's until reset).
    void setPostProcInterp(const scene::PostProc* from, const scene::PostProc* to, float t) { ppOverride_ = true, ppFrom_ = from, ppTo_ = to, ppT_ = t; }
    // r5 spec 8: the director stops reading song.anim (game_lost / game_win_camera).
    void disable() { disabled_ = true; }
    bool disabled() const { return disabled_; }
    // Cut to a category now (shot LOSE / WIN ...), if the current dir has one.
    void forceCategory(const std::string& cat) { category_ = cat, shotDirty_ = true; }
    // scenetrigger from a script (find_first_abbeyroad, dream_outfit).
    void sceneTrigger(const std::string& name) { applySceneTrigger(name); }
    std::string firstAbbeyroad() const;
    bool dream() const { return dream_; }
    // r5 spec 5.2: the dream_outfit key's symbol, pending until the band takes it.
    bool takeDreamOutfit(std::string& sym) {
        if (!dreamPending_) return false;
        dreamPending_ = false, sym = dreamOutfit_;
        return true;
    }
    void setDreamOutfit(const std::string& sym) { if (dream_) dreamOutfit_ = sym, dreamPending_ = true; }
    // The current scene dir's path contains abbeyroad (r5 spec 5.2 step 1).
    bool abbey() const { return currentDir_ && currentDirName().find("abbeyroad") != std::string::npos; }
    // gd09 C9 (r6 1.2): each member's `<m>.env` in the current dir (and its
    // sub-dirs), looked up on every dir change (null when absent); envGen()
    // is bumped with each lookup. Members: george, john, paul, ringo.
    const scene::Environ* memberEnv(const std::string& member) const {
        auto it = memberEnvs_.find(member);
        return it == memberEnvs_.end() ? nullptr : it->second;
    }
    int envGen() const { return envGen_; }
    int envApplied = -1;  // the App's last applied envGen
    // An object of the current dir (and its sub-files), or null.
    scene::Object* findInCurrent(const std::string& name) const;

private:
    struct Set {
        std::string prop;
        rbprop::KeySet keys;
        int last = -2;
    };
    const scene::CamShot* pick(const std::string& category);
    void setCurrentDir(const scene::Directory* d);
    std::vector<const scene::Directory*> dirsOf(const scene::Directory* dir) const;
    void applySceneTrigger(const std::string& name);
    int keyAt(const rbprop::KeySet& k, float frame) const;

    const Venue& venue_;
    SongPref pref_;
    WorldPlan plan_;
    bool dream_ = false;
    std::vector<Set> sets_;
    std::map<std::string, const scene::Directory*> venueDirs_, sceneDirs_;
    std::map<const scene::Directory*, std::vector<const scene::Directory*>> owners_;
    const scene::Directory* currentDir_ = nullptr;
    const scene::Directory* backdrop_ = nullptr;  // greenscreendir
    const scene::Directory* charsDir_ = nullptr;
    const scene::Directory* activeScene_ = nullptr;
    const scene::P9WaypointConfiguration* waypoints_ = nullptr;
    std::map<std::string, std::vector<const scene::CamShot*>> order_;  // per category, round-robin
    const scene::CamShot* current_ = nullptr;
    const scene::CamShot* pending_ = nullptr;
    std::string category_;
    uint32_t config_ = 0;
    bool shotDirty_ = false;
    const scene::PostProc* ppFrom_ = nullptr;
    const scene::PostProc* ppTo_ = nullptr;
    float ppT_ = 0;
    const scene::PostProc* pp16mm_ = nullptr;  // film_16mm.pp (C23)
    float ppThreshold_ = -1;
    void flushStartTrigger();
    int cuts_ = 0;
    int placement_ = 0;
    // r5 spec 6.1 / 8.
    std::string lastTrig_;
    const scene::Directory* lastTrigDir_ = nullptr;
    const scene::PostProc* force_ = nullptr;
    float forceBlend_ = 0, forceRate_ = 0;
    double lastSeconds_ = -1;
    bool ppOverride_ = false, disabled_ = false;
    std::string dreamOutfit_;
    bool dreamPending_ = false;
    std::map<std::string, const scene::Environ*> memberEnvs_;
    std::map<const scene::CamShot*, bool> crowdOk_;
    int envGen_ = 0;
    // gd09 C16.
    const scene::EventTrigger* startTrig_ = nullptr;
    const scene::EventTrigger* startReset_ = nullptr;
    bool startPending_ = false;
    bool configDirty_ = false;
    uint32_t camSeed_ = 0;
    void shuffle(std::vector<const scene::CamShot*>& list) const;
};

}  // namespace p9
