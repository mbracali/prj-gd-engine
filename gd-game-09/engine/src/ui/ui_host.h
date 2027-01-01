// SPDX-License-Identifier: LicenseRef-GDE-PolyForm-NC-1.0.0-plus-terms
// Guitar Dream Engine, https://github.com/mbracali/prj-gd-engine. See LICENSE and LICENSE-ADDITIONAL-TERMS.md.
#pragma once

#include <array>
#include <string>
#include <utility>
#include <vector>

class BandPerformer;
class Player;
struct SongInfo;
class ScriptObject;
struct Value;

// What the UI (ui/ui_manager.h) asks of the program: the song code (app.cpp
// keeps GH2's track, HUD, player and mixer), audio and videos. GH2's
// GamePanel / TrackPanel / HudPanel scripts call these through their
// native methods.
class UiHost {
public:
    virtual ~UiHost() = default;

    virtual const std::vector<SongInfo>& songs() const = 0;

    // GamePanel enter: loads the song and gets the track and HUD ready (the
    // song clock waits at the lead-in until gameBegin). False with `error`
    // when the song cannot be loaded.
    struct GameSetup {
        std::string song;
        int difficulty = 1;     // 0 Easy .. 3 Expert
        bool autoplay = false;  // gamecfg force_autoplay (attract mode)
        bool lefty = false;
        int syncOffsetMs = 0;   // options sync_offset
        float bandVolume = 1, guitarVolume = 1;
        bool fastIntro = false;  // game set fast_intro (a restart skips most of the lead-in)
        // The players' look (PlayerConfig: outfit, guitar, skin; empty: the song's quickplay one).
        std::array<std::string, 2> outfit, guitar, skin;
        // GamePanel's encore state (0x822CA6E0 / 0x822CA5D0): the song may
        // unlock an encore (the crowd calls for it: game_won_msg $encore,
        // encore_lost, the band's encore spot), the encore itself plays (the
        // encore intro, the crowd full); the career's last song.
        bool encoreCheck = false, encoreFx = false, campaignFinal = false;
        // The mode (gamecfg mode, config/modes.dta): quickplay, career,
        // attract, multi_coop (co-op), multi_vs (face-off: each player owns
        // the face-off sections' gems), multi_fo (pro face-off: both play
        // every gem) [C: docs/multiplayer.md]; its num_players.
        std::string mode = "quickplay";
        int numPlayers = 1;
        // Per player: the difficulty (player 0's is `difficulty`), the part
        // played (song_provider get_instrument: guitar, bass or rhythm; the
        // co-op lead plays PART GUITAR COOP when the chart has it), lefty,
        // and the pad (input slot) that plays it (gamecfg set_player).
        std::array<int, 2> difficulties{1, 1};
        std::array<std::string, 2> parts{"guitar", "guitar"};
        std::array<bool, 2> leftys{false, false};
        std::array<int, 2> pads{0, 1};
        // Rock Band's band (wave 02): every player past the first, up to
        // four in all (the session's player configs): part, difficulty, pad.
        struct RbMember {
            std::string part;
            int difficulty = 1;
            int pad = 1;
        };
        std::vector<RbMember> rbBand;
        // The mode's song_block (config/modes.dta: practice's song_practice_1
        // .. _3, the pre-slowed audio; empty or `song`: the song's own) and
        // skip_intro (practice: GamePanel sends intro_skip, not the intro).
        std::string songBlock;
        bool skipIntro = false;
        // Practice (PS2 0x00106840) [C]: the speed (the song's
        // practice_speeds entry / 100, the chart's clock against the
        // audio's) and the chosen sections' ticks, start of the first and
        // end of the last (-1: the whole song).
        float practiceSpeed = 1;
        int practiceStartTick = -1, practiceEndTick = -1;
    };
    virtual bool gameLoad(const GameSetup& setup, std::string& error) = 0;
    // A song's practice sections (the section provider, PS2 0x0011b678)
    // [C]: the EVENTS track's [section x] events, each to the next (the
    // last to the song's end) [I: the ends], with their ticks and ms and
    // whether the chart of `part` at `difficulty` has a gem in them; and
    // the whole song (full_song: tick 0 to the end).
    struct Section {
        std::string name;
        int startTick = 0, endTick = 0;
        float startMs = 0, endMs = 0;
        bool hasGems = false;
    };
    virtual std::vector<Section> songSections(const std::string& /*song*/, const std::string& /*part*/, int /*difficulty*/, Section& /*full*/) {
        return {};
    }
    // The audio file the game plays (tests: practice plays the slowed one).
    // The background channels' fader (practice: -7.5 dB, -96 dB below 100%).
    virtual float gameBackgroundDb() const { return 0; }
    virtual std::string gameAudioPath() const { return {}; }
    // The tutorials' streaming voice-over (TutorialPanel's VoiceMgr, PS2
    // 0x00140398): one stream (a .vgs of sound.dta's streaming_vo dir) at
    // `volumeDb`; whether it still plays (held by synth pause_all_sfx);
    // stopped (reset_vo).
    virtual bool playVoice(const std::string& /*path*/, float /*volumeDb*/) { return false; }
    // RB: a microphone is there (opened in a song, else probed) and hears someone.
    virtual bool micConnected() { return false; }
    virtual bool micTalking() { return false; }
    virtual bool voicePlaying() { return false; }
    virtual void stopVoice() {}
    // The voice-over held (tut_pause_screen's {tutorial set_paused TRUE}) or let go on.
    virtual void pauseVoice(bool /*paused*/) {}
    // A player's guitar as the tutorial's tuner reads it (PS2 0x0014d6d8
    // reads pad 0): the frets held (bit 0 green) and the strums so far.
    virtual unsigned playerFrets(int /*player*/) { return 0; }
    virtual int playerStrums(int /*player*/) { return 0; }
    // Starts the music and the clock (after every game panel has entered).
    virtual void gameBegin() = 0;
    // A player's slot had a device when the song began and has none now
    // (is_missing_controller; a slot the port plays without, e.g. player 2
    // on one keyboard, never counts).
    virtual bool gameDeviceLost(int /*slot*/) const { return false; }
    // RB's {game lost}: the song was failed.
    virtual bool songLostForUi() const { return false; }
    // GamePanel exit: stops the song.
    virtual void gameEnd() = 0;
    // The developer cheats' {player0 lose} / {player0 win <stars>} (cheats.dta,
    // GD02-045): the song failed now / ended now as won.
    virtual void gameForceLose() {}
    virtual void gameForceWin() {}
    virtual bool gameLoaded() const = 0;
    virtual void gameSetPaused(bool paused) = 0;
    virtual bool gamePaused() const = 0;
    // The beatmatch's pause (beatmatch set_paused, and game set_paused with a song loaded).
    virtual bool musicPaused() const { return gamePaused(); }
    virtual double gameTimeMs() const = 0;     // the song clock (negative in the lead-in)
    // The sounds played since the song began, with their song times (the
    // first 256; --walktest checks the intro's).
    virtual std::vector<std::pair<std::string, double>> gameSfx() const { return {}; }
    // Every sound played by name so far, menus included (the last 1024; tests).
    virtual std::vector<std::string> sfxHistory() const { return {}; }
    // The camera's distance travelled between the intro's start and song
    // time -2000 ms (the INTRO shot moves in every venue), -1 unknown.
    virtual double introCameraTravel() const { return -1; }
    virtual float gameBeat() const = 0;        // the song position in beats
    virtual float songDurationMs() const = 0;  // to the song's end
    virtual const Player* gamePlayer(int index) const = 0;
    // The last song's result per player, kept after the song closes (RB's
    // endgame reads the players' stats once game_screen is gone).
    struct SongResult {
        bool valid = false, failed = false;
        int score = 0, notesHit = 0, gems = 0, longestStreak = 0, stars = 0;
        int percentComplete = 0;  // how far the song got (the fail's time over its length)
        int soloPct = -1;  // A3-113: the solos' share hit (-1: no solo)
    };
    virtual SongResult lastResult(int /*index*/) const { return {}; }
    // The co-op band (game/band_performer.h): its score, streak, stars and
    // meter; nullptr outside co-op.
    virtual const BandPerformer* gameBand() const { return nullptr; }
    // Counts the program keeps per player: "sp_phrases" (Star Power phrases
    // captured), "streaks_broken", "gems" (the chart's gem count).
    virtual int gameCounter(int player, const std::string& key) const = 0;
    // beatmatch set_music_speed / set_paused (the failed song winding down).
    virtual void setMusicSpeed(float speed) = 0;
    // options set_mute_fx: the game sounds silent (the tutorials' muting).
    virtual void setMuteFx(bool /*mute*/) {}
    // The tutorials' player switches (set_whammystarpowerenabled /
    // set_mercuryswitchenabled) on the song's player `index`.
    virtual void setPlayerSwitch(int index, const std::string& name, bool on) = 0;
    // The tutorials' Star Power natives on the song's player `index`:
    // "meter" (fill / empty / set_star_power), "deploy_rate", "phrase_boost".
    virtual void setPlayerStarPower(int /*index*/, const std::string& /*what*/, float /*value*/) {}
    // The song's music volume (dB) reached over `fadeMs`: beatmatch
    // set_volume (the tutorials' muting), music_fader fade (practice's end).
    virtual void setMusicVolume(float /*db*/, float /*fadeMs*/) {}
    virtual void setMusicPaused(bool paused) = 0;
    // A3-012: RB2's tutorial autoplayed Big Rock Ending (start_autoplay_bre):
    // `lane` struck as if by player `index` (with its hit sound when `sound`).
    virtual void tutorialBreStrike(int /*index*/, int /*lane*/, bool /*sound*/) {}

    // GH2's track_panel and hud panels: the track and HUD the program draws
    // (render/track_view.h, render/hud_view.h).
    virtual void trackCommand(const std::string& msg, const std::vector<Value>& args) = 0;
    virtual void hudCommand(const std::string& msg, const std::vector<Value>& args) = 0;
    virtual void drawTrack() = 0;
    virtual void drawHud() = 0;

    // GH2's world_panel: the venue (game/world.h, render/venue_view.h).
    // worldLoad gets the panel's milo (world/<v>/gen/<v>[_mp|_coop].milo_xbox)
    // when it loads, worldEnter comes as it enters (before its script),
    // worldDraw where it draws, worldUnload when it unloads. worldScript is
    // the `world` script object while a venue is up (nullptr otherwise).
    virtual void worldLoad(const std::string& /*path*/) {}
    virtual void worldEnter() {}
    virtual void worldDraw() {}
    virtual void worldUnload() {}
    virtual ScriptObject* worldScript() { return nullptr; }

    // GH2's Synth (audio/synth.h): plays the bank sound `name` (the game's
    // banks of config/sound.dta, then the venue's); false when none has it.
    virtual bool playSfx(const std::string& /*name*/) { return false; }
    // The same with the caller's volume (dB), pan and transpose (ui/sfx_args.h).
    virtual bool playSfxArgs(const std::string& name, float /*volumeDb*/, float /*pan*/, float /*transpose*/) { return playSfx(name); }
    // `synth set_master_vol` / `master_vol` (dB; audio/synth.h).
    virtual void setSfxMasterDb(float /*db*/) {}
    virtual float sfxMasterDb() { return 0; }
    virtual void stopSfx(const std::string& /*name*/) {}
    virtual void stopAllSfx() {}
    virtual void pauseAllSfx(bool /*paused*/) {}
    // Sound effect voices playing and not paused (-1: no sound player); tests.
    virtual int sfxLiveVoices() { return -1; }

    // song_preview: loops the song's (preview a b) section; "" stops it.
    virtual void songPreview(const std::string& songId) = 0;
    // meta_music start / stop: the menus' music loops (config/synth.dta metamusic).
    virtual void menuMusic(bool on) = 0;
    // The credits' music (sfx/streams/credits.mogg, CreditsPanel 0x8229B310).
    virtual void creditsMusic(bool on) = 0;
    // meta play_movie: plays videos/<name> modally.
    virtual void playMovie(const std::string& name) = 0;
    // A looping MoviePanel (the menus' background, videos/<name>): opens it
    // (an empty name closes it) and draws its current picture.
    virtual void menuMovie(const std::string& /*name*/) {}
    virtual bool drawMenuMovie() { return false; }
    // RB2's TexMovie (the shell's shell_movie.tex, videos/shell1..3.bik):
    // videos/<name> playing, looping, into a texture; its gfx::TextureId's id
    // (0: none, e.g. a build without video support).
    virtual uint32_t texMovie(const std::string& /*name*/) { return 0; }
    // The options' volumes (0..1) for the songs, and lefty per player.
    virtual void applyOptions(float bandVolume, float guitarVolume, float fxVolume, bool lefty0, bool lefty1, int syncOffsetMs) = 0;
    // RB2's crowd and vocal track volumes (0..1 gains) on the song's stems.
    virtual void applyStemVolumes(float /*crowd*/, float /*vocals*/) {}
    // The port's Enhanced Options (ui/enhanced_panel.h): a setting's value
    // (enhanced.json in the save folder; its default when unset) and a
    // change, saved and put in effect at once.
    virtual std::string enhancedValue(const std::string& /*key*/) { return {}; }
    // The last frame drawn as a .bmp (the walk test's shots); false if none.
    virtual bool saveScreenshot(const std::string& /*path*/) { return false; }
    virtual void setEnhancedValue(const std::string& /*key*/, const std::string& /*value*/) {}
    // The screen_fit walk (W12F-20): the window made w x h points
    // (windowed), and Enhanced > Screen Fit checked in `mode` ("fit" /
    // "stretch"): the picture's rect, the mouse / touch mapping and the
    // frame's sides. "" when it holds, else what does not.
    virtual void walkWindowSize(int /*w*/, int /*h*/) {}
    virtual std::string screenFitCheck(const std::string& /*mode*/) { return "no screen fit probe in this build"; }
    // An Enhanced Options button: steam_deck (the Steam Deck profile, once),
    // export (a folder dialog), load_settings / load_progress (a file
    // dialog). enhancedStatus: the last one's result ("" none), shown a few
    // seconds by the panel.
    virtual void enhancedAction(const std::string& /*action*/) {}
    virtual std::string enhancedStatus() { return {}; }
    // What the Enhanced Options put in effect, for the walk tests (-1:
    // unknown): "particles", "shake", "touch", "rockband", "xinput",
    // "sharp_ui", "post_original", "post_dof", "post_key", "fx_frames",
    // "fx:<pass>" (the port's chain ran that pass last frame), "shadows",
    // "beams", "motes" (the venue extras last frame), "calibration_ms".
    virtual int enhancedState(const std::string& /*key*/) { return -1; }
    // The Enhanced Options' backdrop: a still shot of the second venue with
    // the band posed, while the screen is up; drawMenuBackdrop draws it
    // (false when there is none).
    virtual void menuBackdrop(bool /*on*/) {}
    virtual bool drawMenuBackdrop() { return false; }
    // The backdrop's band is posed and its singer framed on the right (tests).
    virtual bool menuBackdropFramed() { return false; }
    virtual void quit() = 0;
    // Rock Band: the controller type of local player `pad`'s instrument
    // (kControllerDrum 0, kControllerGuitar 1, kControllerVocals 2,
    // kControllerNone 3, config/macros.dta): the drum kit and the
    // microphone as devices, or the player's choice in GAMEPADS.
    virtual int controllerType(int /*pad*/) { return 1; }
    // The Beatles: Rock Band (card C3): whether local player `pad` plays a
    // plain gamepad (GAMEPADS' Gamepad, GD09_INSTRUMENT=gamepad): the help
    // bar shows the pad's B / A buttons, not the fret bars.
    virtual bool padIsGamepad(int /*pad*/) { return false; }
    // Whether local player `pad` has a controller (the band lobby).
    virtual bool padConnected(int /*pad*/) { return false; }
    // Card C6: the pad is the keyboard's fallback slot only (no controller).
    virtual bool padKeyboardOnly(int /*pad*/) { return false; }
};
