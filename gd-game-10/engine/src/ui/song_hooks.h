// SPDX-License-Identifier: LicenseRef-GDE-PolyForm-NC-1.0.0-plus-terms
// Guitar Dream Engine, https://github.com/mbracali/prj-gd-engine. See LICENSE and LICENSE-ADDITIONAL-TERMS.md.
#pragma once

#include <array>
#include <cstdint>
#include <map>
#include <memory>
#include <set>
#include <string>
#include <vector>

#include "data/qb.h"
#include "ui/fx2d.h"
#include "ui/hud_widgets.h"
#include "game/match.h"  // kAttacks (the battle power-up count)

class Canvas;
class Disc;
class FrontEnd;
class Mixer;
class SongScreen;
class TextureCache;

// GH3's own song scripts over the port's native game core (D10,
// docs/FINDINGS.md "The song path: scripts vs C"). The native judge
// (game/match, game/player) produces what GH3's C functions decide; this
// raises what those C functions raise, on the front end's VM:
//  - the gameplay events (hit_notes, hit_note, missed_note,
//    unnecessary_note, star_hit_note, star_sequence_bonus, star_miss_note,
//    whammy_on / _off, first_gem, firstnote_window_open), with the C's
//    parameters, to the handlers create_guitar_events registered
//    (event_spawner -> GuitarEvent_*) [C 0x8211EC00, 0x8211F328,
//    0x8211F7B0, 0x8211E4E8, 0x8211E8B8, 0x8211C9D0, 0x82121C58, 0x82120260];
//  - the scripts the C spawns (guitarevent_multiplier<n>xon / xoff,
//    show_star_power_ready, star_power_activate_and_drain, the crowd's
//    crowd_transition_sfx_* / change_crowd_looping_sfx) [C 0x8210BB40,
//    0x8210C800, 0x8210CB10, 0x8210C5B8, 0x821131E4, 0x8210F200];
//  - the fretbar iterators' GuitarEvent_PreFretbar / GuitarEvent_Fretbar,
//    the song's event arrays (<song>_scripts, _anim, _triggers, _cameras,
//    _lightshow, _crowd, _drums, _performance and the crowd / drums note
//    maps) at their times, the venue's GuitarEvent_EnterVenue [C scripts
//    gem_scroller, event_iterator, notemap_iterator, start_gem_scroller];
// with playerN_status kept current from the judge every frame, and the
// natives those scripts call (sound busses, 2D particle systems, the
// CFuncs whose work the native core already did).
class SongHooks {
public:
    SongHooks(FrontEnd& fe, Mixer& mixer, const Disc& disc, TextureCache& textures);
    ~SongHooks();
    // The song started (SongScreen::start succeeded).
    void begin(SongScreen& s);
    // One 60 Hz judge step (SongScreen::onStep).
    void step(SongScreen& s, double stepMs);
    // A rendered frame at song time `nowMs`: the proxy elements follow the
    // native highway (call before the front end's frame).
    void frame(SongScreen& s, double nowMs);
    // The 2D particle systems over the HUD and the scripts' elements.
    void draw(Canvas& c, double nowMs);
    // The song is over (`killed`: quit / restart from the pause menu).
    void end(bool killed);
    // The pause menu: the song's scripts wait (GH3 pauses its game scripts).
    void setPaused(bool paused);
    bool active() const { return active_; }
    // gh4's HUD (GD10-063): built by setup_band_hud, its widgets driven here.
    bool gh4Hud() const { return gh4Hud_; }
    const HudWidgets& hudWidgets() const { return hud_; }
    int hudMessages() const { return messages_; }

    struct Counters {
        std::map<std::string, uint64_t> events;    // gameplay events raised, by name
        std::map<std::string, uint64_t> spawned;   // scripts the C side spawned, by name
        std::map<std::string, uint64_t> arrays;    // event-array / note-map scripts run, by name
        std::map<std::string, uint64_t> sounds;    // SoundEvent events played during the song, by name
        uint64_t nativeSkipped = 0;                // event-array entries the native core already plays
        uint64_t bussEffects = 0, bussParams = 0, particles2d = 0, absorbed = 0;
    };
    const Counters& counters() const { return k_; }
    // The counters as one log line (song end).
    std::string summary() const;

private:
    void addNatives();
    void broadcast(const char* event, int player, qb::Struct data);
    uint32_t spawnTracked(uint32_t script, const qb::Struct& params, const char* counterName, std::map<std::string, uint64_t>& counter);
    void syncStatus(SongScreen& s, int p);
    // The intro's and the song end's sounds and movie the port's native
    // intro / end leave to it (play_intro's scripts, win_song's movie).
    void introAndEndMedia(SongScreen& s, double nowMs);
    void buildInputArray(SongScreen& s, int p);
    void loadSongScripts(SongScreen& s);
    void eventArrays(SongScreen& s, double nowMs);
    void createProxy(uint32_t id, uint32_t parent);
    void destroyProxies();
    bool elementPos(uint32_t id, float& x, float& y) const;
    qb::Struct playerParams(int p) const;

    FrontEnd& fe_;
    Mixer& mixer_;
    const Disc& disc_;
    TextureCache& tex_;
    SongScreen* song_ = nullptr;
    bool active_ = false, paused_ = false;
    int players_ = 1;
    double nowMs_ = 0;
    Fx2D fx_;
    Counters k_;
    std::set<uint32_t> runs_;  // the runs spawned for the song (and theirs)
    std::vector<uint32_t> proxies_;
    struct PerPlayer {
        int lastRun = 0;
        float lastStar = 0;
        size_t arraySize = 0;
        bool firstGem = false, firstWindow = false;
        uint32_t firstGemId = 0;
        int firstNote = -1;
        std::set<int> taps;  // notes of this step hit by a hammer-on / pull-off
        bool whammyHeld = false;  // a sustain held last step
    };
    std::array<PerPlayer, 2> pp_{};
    float lastCrowd_ = 1;
    std::array<int, 2> lastCards_{}, lastFired_{};
    std::array<std::array<int, kAttacks>, 2> lastByAttack_{};
    // attack_bolt's and bite_particle's 2D sparks (Create2DParticleSystem in
    // fx_) and their Destroy2DParticleSystem times [C scripts].
    std::array<double, 2> lastBolt_{-1e9, -1e9};
    struct FxEnd {
        uint32_t id = 0;
        double at = 0;
        bool whenEmpty = false;
    };
    std::vector<FxEnd> fxEnds_;
    size_t fretbar_ = 0, preFretbar_ = 0;
    struct Timed {
        double time = 0;
        uint32_t script = 0;
        qb::Struct params;
        const char* array = "";
    };
    std::vector<Timed> timed_;  // the event arrays and note maps, by time
    size_t timedAt_ = 0;
    std::vector<std::pair<float, uint32_t>> pushedBuss_;  // PushSoundBussParams' stack (the guitar buss's vol)
    uint64_t soundsAtStart_ = 0;
    // GuitarEvent_StarSequenceBonus's big_bolt<p><n> sprites: drawn here as
    // sys_Big_Bolt01's flip-book (the screen elements stay hidden).
    struct Bolt {
        uint32_t id = 0;
        double born = 0;
    };
    std::vector<Bolt> bolts_;
    std::array<bool, 3> introSfx_{};  // play_intro's highway / ripple / HUD sounds started
    std::vector<double> markers_;  // <song>_markers' times (current_section_array)
    int sectionEntry_ = -1;        // current_section_array_entry as last set (-1: not followed)
    void frameSection(double now);
    bool winMovie_ = false;           // win_song's movie preloaded
    double transitionAt_ = -1e18;     // the start transition's first frame (song ms; -1e18: not yet)
    bool startRendered_ = false;      // its Transition_StartRendering ran
    // careerintro (W12F-18): Common_CareerIntro_Transition's front-end
    // entries (disable_pause, CareerIntro_Transition_EcstacyOfGold,
    // CareerIntro_Transition_TitleCard; ResetSlomo's enable_pause at its end),
    // ms from the transition's start, in order.
    std::vector<std::pair<double, uint32_t>> trFe_;
    size_t trFeAt_ = 0;
    // gh4's HUD (GD10-063; GD10_HUD_LEGACY=1: GH3's Hud2D as before).
    void beginHud(SongScreen& s);
    void frameHud(SongScreen& s, double now);
    HudWidgets hud_;
    bool gh4Hud_ = false, hudShown_ = false;
    std::array<std::vector<double>, 4> basePrefix_;  // each player's base score of notes [0, i) (projected_song_stars)
    std::array<bool, 4> streakOn_{};                  // player<n>_streak_started raised
    bool bulbsOn_ = false;                            // starpower_bulbs_unhide raised
    int hudPlayers_ = 1;                              // the gh4 HUD's players (GD10-067: 2 in face-off)
    // gh4's in-song messages (GD10-068): each player's last streak, Star
    // Power and whether a note was missed yet (hot start).
    bool gh4Messages_ = false;
    int messages_ = 0;  // the message scripts spawned (walk checks)
    std::array<int, 4> msgRun_{};
    std::array<float, 4> msgSp_{};
    std::array<bool, 4> msgMissed_{};
    void frameMessages(SongScreen& s, const std::array<HudWidgets::Values, 4>& v, double now);
};
