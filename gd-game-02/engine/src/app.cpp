// SPDX-License-Identifier: LicenseRef-GDE-PolyForm-NC-1.0.0-plus-terms
// Guitar Dream Engine, https://github.com/mbracali/prj-gd-engine. See LICENSE and LICENSE-ADDITIONAL-TERMS.md.
#include "app.h"

#include <SDL3/SDL.h>

#include <algorithm>
#include <bit>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <functional>
#include <map>
#include <memory>
#include <mutex>
#include <sstream>
#include <stdexcept>
#include <string>
#include <vector>

#include "app_ids.h"
#include "audio/audio_device.h"
#include "audio/mixer.h"
#include "audio/preview_loader.h"
#include "audio/synth.h"
#include "char/midi_parser.h"
#include "data/dta.h"
#include "data/game_data.h"
#include "data/json.h"
#include "devaids/menu_keys.h"
#include "devaids/screenshot.h"
#include "game/autoplay.h"
#include "game/band.h"
#include "game/band_performer.h"
#include "game/camera_director.h"
#include "game/key_script.h"
#include "game/light_presets.h"
#include "game/foreign_songs.h"
#include "game/song_db.h"
#include "game/song_setup.h"
#include "game/venue.h"
#include "game/crowd.h"
#include "game/world.h"
#include "game/world_driver.h"
#include "input/input.h"
#include "platform/app_icon.h"
#include "platform/disc_picker.h"
#include "platform/paths.h"
#include "render/canvas.h"
#include "render/core_backend.h"
#include "render/hdr_output.h"
#include "render/highway.h"
#include "render/hud_view.h"
#include "render/scene_gpu.h"
#include "render/track_view.h"
#include "render/band_view.h"
#include "render/venue_view.h"
#include "scene/milo.h"
#include "script/script.h"
#include "tests/walktest.h"
#include "ui/enhanced_panel.h"
#include "ui/screen_text.h"
#include "ui/ui_host.h"
#include "ui/ui_manager.h"
#include "video/wmv_player.h"
#include "gd/core/render/screen_fit.h"
#include "gd/core/audio/speed_options.h"

namespace {

// GH2's song start (GamePanel start 0x822CCA60, poll 0x822CDEB8) [C]: the
// song clock starts at minus the length of the INTRO shot GamePanel draws
// from the world's picker (INTRO_ENCORE for an encore; a fast intro, the
// restart from the pause menu, at track_extend_sec); `extend_track` runs at
// song time track_extend_sec (game.dta (track_extend_sec -2): at once when
// the clock starts later), and past -25 ms the intro clock hands over to the
// song stream (0x822CB260) and the controllers come on (0x822CED30 /
// 0x822E2510). Without a venue shot the clock starts at track_extend_sec
// [I].
constexpr double kTrackExtendMs = -2000;
constexpr double kLeadInMs = -kTrackExtendMs;
constexpr float kControllersLiveMs = -25;
// How long the highway stays after the song's [end] before the song closes
// (longer once the track explodes: track_explode.filt runs 160 frames).
constexpr float kOutroMs = 2000;
constexpr float kExplodeOutroMs = 6000;
// game.dta LOSE_MUSIC_SLOW_SEC: a failed song's music winds down to a stop.
constexpr float kLoseSlowMs = 2000;
// A failed song's outro (the slow-down, then SONG FAILED a moment) [I].
constexpr float kLoseOutroMs = 3000;
constexpr uint64_t kMinFrameNs = 4'000'000;

// songs.dtb's per-channel lists as mixer tracks: vols are dB [I: by name and
// range], pans -1..1, and the channels flagged in `cores` (exactly the
// guitar channels [C data]) are the ones muted while the player misses [I].
// The song's mode (config/modes.dta, docs/multiplayer.md): GH2's
// multi_vs is face-off (each player owns the face-off sections' gems),
// multi_fo pro face-off (both play every gem), multi_coop co-op. Without
// the menus, development aid GD02_MODE=faceoff|proface|coop|practice plays
// that mode with a second, autoplaying player (GD02_DIFF2=0..3 its
// difficulty, GD02_PARTS=<p0>,<p1> the co-op parts, e.g. guitar,bass).
enum class DevMode { Single, FaceOff, ProFaceOff, Coop, Practice };
DevMode devMode() {
    const char* m = SDL_getenv("GD02_MODE");
    const std::string v = m ? m : "";
    if (v == "faceoff" || v == "vs" || v == "multi_vs") return DevMode::FaceOff;
    if (v == "proface" || v == "pro" || v == "fo" || v == "multi_fo") return DevMode::ProFaceOff;
    if (v == "coop" || v == "multi_coop") return DevMode::Coop;
    if (v == "practice") return DevMode::Practice;
    return DevMode::Single;
}
DevMode modeOf(const std::string& gh2Mode) {
    if (gh2Mode == "multi_vs") return DevMode::FaceOff;
    if (gh2Mode == "multi_fo") return DevMode::ProFaceOff;
    if (gh2Mode == "multi_coop") return DevMode::Coop;
    if (gh2Mode == "practice") return DevMode::Practice;
    return DevMode::Single;
}
bool twoPlayers(DevMode m) { return m == DevMode::FaceOff || m == DevMode::ProFaceOff || m == DevMode::Coop; }
const char* hudFile(DevMode m) {
    switch (m) {
    case DevMode::FaceOff: case DevMode::ProFaceOff: return "hud_vs.milo";
    case DevMode::Coop: return "hud_coop.milo";
    case DevMode::Practice: return "hud_practice.milo";
    default: return "hud_sp.milo";
    }
}

bool envOn(const char* name) {
    const char* v = SDL_getenv(name);
    return v && *v && *v != '0';
}

// Two players (`parts`: their instruments): each player's (tracks
// (<instrument> channels)) are muted while that player misses; the guitar
// volume applies to both [I: GH2's per-player UnmuteBeatMatchAudio].
std::vector<Mixer::Track> mixerTracks(const SongAudio& a, const std::array<std::string, 2>* parts = nullptr) {
    std::vector<Mixer::Track> tracks(a.pans.size());
    auto channelsOf = [&](const std::string& inst) {
        auto it = a.tracks.find(inst);
        return it == a.tracks.end() ? std::vector<int>{} : it->second;
    };
    for (size_t c = 0; c < tracks.size(); ++c) {
        tracks[c].pan = a.pans[c];
        if (parts) {
            for (int ch : channelsOf((*parts)[0])) tracks[c].guitar = tracks[c].guitar || size_t(ch) == c;
            if ((*parts)[1] != (*parts)[0])
                for (int ch : channelsOf((*parts)[1])) tracks[c].guitar2 = tracks[c].guitar2 || size_t(ch) == c;
        } else {
            tracks[c].guitar = c < a.cores.size() && a.cores[c] == 1;
        }
        tracks[c].volume = c < a.vols.size() ? std::pow(10.0f, a.vols[c] / 20.0f) : 1.0f;
        tracks[c].songPart = true;
    }
    return tracks;
}

// A player's chart (docs/multiplayer.md): the instrument's PART track; the
// co-op lead's is PART GUITAR COOP (midi_suffix COOP) when the chart has it
// [C data], the others fall back to the plain part [I].
Part partFor(const Song& song, const std::string& instrument, bool coop) {
    if (instrument == "bass" && song.hasPart[size_t(Part::Bass)]) return Part::Bass;
    if (instrument == "rhythm" && song.hasPart[size_t(Part::Rhythm)]) return Part::Rhythm;
    if (coop && song.hasPart[size_t(Part::GuitarCoop)]) return Part::GuitarCoop;
    return Part::Guitar;
}

// A section of a .mogg looped (song_preview: songs.dta (preview a b) with a
// fade in and out [I: GH2's fade times]; the menu music: the whole loop).
class LoopSource final : public AudioSource {
public:
    LoopSource(std::unique_ptr<AudioSource> s, double startMs, double endMs, double fadeMs)
        : s_(std::move(s)), start_(uint64_t(std::max(0.0, startMs) * s_->sampleRate() / 1000.0)) {
        end_ = endMs > startMs ? uint64_t(endMs * s_->sampleRate() / 1000.0) : s_->lengthFrames();
        end_ = std::min<uint64_t>(std::max<uint64_t>(end_, start_ + 1), s_->lengthFrames() ? s_->lengthFrames() : end_);
        fade_ = uint64_t(fadeMs * s_->sampleRate() / 1000.0);
        s_->seek(start_);
        pos_ = start_;
    }
    int channels() const override { return s_->channels(); }
    int sampleRate() const override { return s_->sampleRate(); }
    int decode(float* const* out, int frames) override {
        int done = 0;
        std::vector<float*> ptr(static_cast<size_t>(channels()));
        while (done < frames) {
            if (pos_ >= end_) {
                s_->seek(start_);
                pos_ = start_;
            }
            for (int c = 0; c < channels(); ++c) ptr[size_t(c)] = out[c] + done;
            const int want = int(std::min<uint64_t>(uint64_t(frames - done), end_ - pos_));
            const int n = s_->decode(ptr.data(), want);
            if (n <= 0) {
                if (pos_ == start_) break;  // nothing decodes
                pos_ = end_;
                continue;
            }
            if (fade_ > 0)
                for (int i = 0; i < n; ++i) {
                    const uint64_t p = pos_ + uint64_t(i);
                    const float g = std::min({1.0f, float(p - start_) / float(fade_), float(end_ - p) / float(fade_)});
                    for (int c = 0; c < channels(); ++c) ptr[size_t(c)][i] *= g;
                }
            pos_ += uint64_t(n);
            done += n;
        }
        return done;
    }

private:
    std::unique_ptr<AudioSource> s_;
    uint64_t start_ = 0, end_ = 0, pos_ = 0, fade_ = 0;
};

// Enhanced > Graphics / Audio Backend as this start of the game uses them
// (startupGraphicsBackend / startupAudioBackend in app.h): read from
// enhanced.json once, at the start of App::run (each restart reads it again).
struct StartupBackends {
    bool latched = false;
    std::string graphics = ui::defaultGraphicsBackend(), audio = "local";  // GDALL-050
};
StartupBackends& startupBackends() {
    static StartupBackends b;
    return b;
}
void latchStartupBackends();
// The walk test's own save folder (GD02_SAVE_DIR), made once a process: a
// restart (Restart Now) keeps it.
void prepareWalkDirs();

class App final : public UiHost {
public:
    explicit App(const Options& o) : options_(o), difficulty_(std::clamp(o.difficulty, 0, kDifficultyCount - 1)) {}
    int run();
    bool restartAsked() const { return restart_; }

    // ---- UiHost (GH2's menus around the song)
    const std::vector<SongInfo>& songs() const override { return songs_; }
    bool gameLoad(const GameSetup& setup, std::string& error) override;
    void gameBegin() override;
    bool gameDeviceLost(int slot) const override { return slot >= 0 && slot < 2 && hadDevice_[slot] && !input_.padConnected(slot); }
    void gameEnd() override { endSong(); }
    void gameForceLose() override { failAtMs_ = -1e30f; }
    void gameForceWin() override {
        if (song_) song_->endMs = std::min(song_->endMs, lastT_);
    }
    bool gameLoaded() const override { return player_ != nullptr; }
    void gameSetPaused(bool paused) override {
        paused_ = paused;
        mixer_.setPaused(paused || musicPaused_);
        if (world_) world_->crowd().audio().setPaused(paused);
        if (synth_) synth_->setPaused(paused);
    }
    bool gamePaused() const override { return paused_; }
    bool musicPaused() const override { return musicPaused_; }
    double gameTimeMs() const override { return lastT_; }
    std::vector<std::pair<std::string, double>> gameSfx() const override { return songSfx_; }
    std::vector<std::string> sfxHistory() const override { return sfxHistory_; }
    double introCameraTravel() const override { return introCamTravel_; }
    float gameBeat() const override {
        return song_ ? float(song_->tempo.msToTick(std::max(0.0f, lastT_)) / std::max(1, song_->tempo.division())) : 0.0f;
    }
    float songDurationMs() const override { return song_ ? song_->endMs : 0.0f; }
    std::vector<Section> songSections(const std::string& song, const std::string& part, int difficulty, Section& full) override;
    float gameBackgroundDb() const override { return mode_ == DevMode::Practice ? practiceBackgroundDb() : 0.0f; }
    std::string gameAudioPath() const override { return audio_ ? audio_->moggPath : std::string(); }
    bool playVoice(const std::string& path, float volumeDb) override;
    bool voicePlaying() override;
    void stopVoice() override;
    void pauseVoice(bool paused) override;
    unsigned playerFrets(int player) override { return player >= 0 && player < 2 ? padFrets_[size_t(player)] : 0u; }
    int playerStrums(int player) override { return player >= 0 && player < 2 ? padStrums_[size_t(player)] : 0; }
    const Player* gamePlayer(int index) const override { return index == 0 ? player_.get() : player2_.get(); }
    const BandPerformer* gameBand() const override { return coopBand_.get(); }
    int gameCounter(int player, const std::string& key) const override;
    void setPlayerSwitch(int index, const std::string& name, bool on) override {
        Player* p = index == 0 ? player_.get() : player2_.get();
        if (!p) return;
        if (name == "whammy_star_power") p->setWhammyStarPowerEnabled(on);
        else if (name == "mercury_switch") p->setMercurySwitchEnabled(on);
    }
    void setPlayerStarPower(int index, const std::string& what, float value) override {
        Player* p = index == 0 ? player_.get() : player2_.get();
        if (!p) return;
        if (what == "meter") p->setStarMeter(value);
        else if (what == "deploy_rate") p->setDeployRate(value);
        else if (what == "phrase_boost") p->setPhraseBoost(value);
    }
    void setMusicSpeed(float speed) override { mixer_.setSpeed(std::max(0.0f, speed)); }
    void setMuteFx(bool mute) override {
        fxMuted_ = mute;
        if (synth_) synth_->setFxVolumeDb(mute ? -96.0f : fxVolumeDb_);
    }
    void setMusicVolume(float db, float fadeMs) override { mixer_.setVolumeDb(db, fadeMs); }
    void setMusicPaused(bool paused) override {
        if (paused != musicPaused_) beatmatchControllers(!paused);
        musicPaused_ = paused;
        mixer_.setPaused(paused || paused_);
    }
    void trackCommand(const std::string& msg, const std::vector<Value>& args) override;
    void hudCommand(const std::string& msg, const std::vector<Value>& args) override;
    void drawTrack() override;
    void drawHud() override;
    void worldLoad(const std::string& path) override;
    void worldEnter() override;
    void worldDraw() override { drawWorld(); }
    void worldUnload() override { unloadVenue(); }
    ScriptObject* worldScript() override { return world_ ? world_->script() : nullptr; }
    void songPreview(const std::string& songId) override;
    void menuMusic(bool on) override;
    void creditsMusic(bool on) override;
    void playMovie(const std::string& name) override;
    void applyOptions(float band, float guitar, float fx, bool lefty0, bool lefty1, int syncOffsetMs) override;
    void quit() override { running_ = false; }
    bool playSfx(const std::string& name) override { return playSfxArgs(name, 0, 0, 0); }
    bool playSfxArgs(const std::string& name, float volumeDb, float pan, float transpose) override;
    void setSfxMasterDb(float db) override {
        if (synth_) synth_->setMasterVolumeDb(db);
    }
    float sfxMasterDb() override { return synth_ ? synth_->masterVolumeDb() : 0.0f; }
    void stopSfx(const std::string& name) override;
    void stopAllSfx() override {
        if (synth_) synth_->stopAll();
    }
    bool saveScreenshot(const std::string& path) override { return ::saveScreenshot(canvas_, path); }
    std::string enhancedValue(const std::string& key) override;
    void setEnhancedValue(const std::string& key, const std::string& value) override;
    void walkWindowSize(int w, int h) override;
    std::string screenFitCheck(const std::string& mode) override;
    // A window point (SDL_GetWindowSize units) in menu units: the picture's
    // own mapping, letterboxed or stretched (Enhanced > Screen Fit, W12F-20);
    // the mouse and touch both go through it.
    void windowToMenu(float wx, float wy, float& mx, float& my) const;
    void enhancedAction(const std::string& action) override;
    std::string enhancedStatus() override { return userFilesStatus_; }
    int enhancedState(const std::string& key) override;
    void menuBackdrop(bool on) override;
    bool drawMenuBackdrop() override;
    bool menuBackdropFramed() override;
    void pauseAllSfx(bool paused) override {
        if (synth_) synth_->setPaused(paused);
    }
    int sfxLiveVoices() override { return synth_ ? synth_->liveVoices() : -1; }

private:
    bool loadData(const std::string& path);
    void startUi();
    void frameNeedData();
    bool loadSong(const SongInfo& info, int difficulty, bool autoplay, float band, float guitar, bool fastIntro);
    void beginSong();
    bool startSong(size_t index);
    void endSong();
    void setupPractice();
    float practiceBackgroundDb() const;
    void makeGameParsers();
    void dropGameParsers();
    void loadGameParsers(const SongAudio& audio);
    void handleEvent(const SDL_Event& e);
    void handleAction(const InputEvent& a);
    // Mouse support in the menus (gd01's): `button` 0 hover, 1 left click, 3
    // right click (back); menu units. menuWheel: -1 up, +1 down. Both only
    // while the menus have the screen (not during a song).
    void menuMouse(float x, float y, int button);
    void menuWheel(int dir);
    bool menuMouseAllowed() const;
    // The mouse pointer: shown while the mouse moves in the menus, hidden
    // after 3 s without it, on a key or controller press and in a song.
    void updateCursor();
    bool cursorShown_ = true;
    bool inputLog_ = false;  // GD02_INPUTLOG=1: every input action
    double mouseMovedMs_ = -1e9;
    void playerAction(const InputEvent& a);
    void updateSong(float t);
    void updateIntro(float t);
    void gameSounds(int player, const std::vector<PlayerEvent>& events);
    void gameCallbacks(int player, const std::vector<PlayerEvent>& events, size_t k);
    float songClock();
    void frameSong();
    void frameUi();
    void drawSong(float t);
    void logPerf(uint64_t periodNs, int frames, uint64_t maxNs, uint64_t limitNs);
    void drawWorld();
    bool loadVenue(const std::string& venue, VenueVariant variant);
    void unloadVenue();
    void startBand(const SongInfo& info, const Song& song, bool backdrop = false);
    void loadEnhanced();
    void saveEnhanced();
    void applyEnhanced();
    // The Enhanced Options that change the picture (post-processing, the
    // camera, particles, lights), on the renderer, the venue and the band.
    void applyEnhancedLook();
    void enhancedFrame(gfx::Renderer& r);
    VenueView::EnhancedLook enhancedLook_;
    float starBlur_ = 0;
    double starBlurAt_ = 0;
    void pollUserFiles();
    void exportUserFiles(const std::string& dir);
    bool importSettings(const std::string& file);
    bool importProgress(const std::string& file);
    void updateBackdrop();
    void drawFpsCounter();
    // Enhanced Options only: "Graphics: X   Audio: Y", the backends this run uses.
    void drawBackendLabel();
    // The graphics backend that draws now (after any fallback): "local" until
    // the gd-engine-core renderer lands (GDCORE-008; the graphics work returns
    // the device's real id here).
    std::string graphicsBackendNow() const { return gfx::backendId(gfx::rendererBackend()); }  // what draws (after a fallback)
    // The audio backend that plays now (after any fallback).
    static std::string audioBackendNow() {
        const std::string b = audiodev::backend();
        return b.empty() ? std::string("local") : b;
    }
    // Enhanced Options > Enable Touch Controls: the track's lanes for the
    // fingers (Input::setTouchLanes) and the on-screen buttons.
    void updateTouchLanes();
    void drawTouchButtons();
    void frameList();
    bool prepareTrack();
    void stopMusic();
    void shootScreens();
    void recordSfx(const std::string& name);  // UiHost::gameSfx / sfxHistory

    Options options_;
    int difficulty_;
    SDL_Window* window_ = nullptr;
    Canvas canvas_;
    Mixer mixer_;
    std::unique_ptr<GameData> data_;
    Rules rules_;
    // Enhanced > Song Speed / Track Speed (GDALL-053 / 054), read when a song
    // loads: the song's speed (1 in practice, which has its own), the factor
    // on the difficulty's track speed, and the rules the players use (the
    // hit window x the song speed above 100 %).
    double songSpeed_ = 1;
    float trackFactor_ = 1;
    Rules playRules_;
    std::vector<SongInfo> songs_;
    ForeignLibrary foreignLib_;  // additive songs: discs the launcher shared (GDALL-042)
    bool running_ = true;
    bool restart_ = false;  // Enhanced's Restart Now: runApp starts the game again
    bool skipBootIntro_ = false;  // Enhanced > Skip Intro, read once when the menus start
    int exitCode_ = 0;
    // The first screen (no disc image yet): the file dialog and its last error.
    DiscPicker picker_;
    std::string dataMessage_;

    // GH2's front end (ui/ui_manager.h); GD02_DEBUG_MENU=1 shows the debug
    // song list instead.
    std::unique_ptr<ui::UiManager> ui_;
    bool debugMenu_ = false;
    double uiStartMs_ = 0;
    MenuKeys menuKeys_;
    int escapes_ = 0;  // Back presses in a row on the main menu (three quit)
    SDL_JoystickID virtualPad_ = 0;  // GD02_VIRTUAL_PAD's controller (GD02_KEYS "j" items)
    std::unique_ptr<WalkDriver> walk_;
    size_t shotsTaken_ = 0;
    double shotDue_ = -1;
    std::string shotScreen_;

    // The song list.
    size_t cursor_ = 0;
    std::string message_;

    // The song being played.
    const SongInfo* info_ = nullptr;
    const SongAudio* audio_ = nullptr;  // its audio block (song, song_coop)
    // The mode's song_block and skip_intro (GameSetup); practice's speed,
    // its sections' ticks and the song time practice_end comes at.
    std::string gh2Mode_;  // the menus' mode (modes.dta)
    std::string songBlock_;
    bool skipIntro_ = false;
    bool crowdRatingActive_ = true;  // GameSetup::crowdRatingActive
    float practiceSpeed_ = 1;
    int practiceStartTick_ = -1, practiceEndTick_ = -1;
    float practiceStartMs_ = 0, practiceEndMs_ = 1e30f;
    bool practiceEndSent_ = false;
    size_t gameBeat_ = 0;  // the next beat line beat / downbeat go to the game for
    // The game's own MIDI parsers (MidiParserMgr, PS2 0x0023f738):
    // events_parser (the EVENTS track's text events as messages: practice's
    // section names) and click_parser (TRIGGERS 24..26: practice's
    // metronome); the band's are its own (game/band.h).
    std::unique_ptr<MidiParserSet> gameParsers_;
    // The tutorial's voice-over (one at a time) and the players' frets
    // held and strums (UiHost::playerFrets / playerStrums).
    SfxPlayer::VoiceId voice_ = 0;
    double voiceEndMs_ = 0;  // without a device: when it would have ended
    std::array<unsigned, 2> padFrets_{};
    std::array<int, 2> padStrums_{};
    std::unique_ptr<MidiParser> eventsParser_;
    DataNode eventsParserDef_;
    std::unique_ptr<Song> song_;
    bool hadDevice_[2] = {};  // each slot had a device at the song's start (gameDeviceLost)
    std::unique_ptr<Player> player_;
    std::unique_ptr<Autoplay> bot_;
    std::unique_ptr<AudioSource> pendingStream_;  // VorbisStream (disc) or a foreign source (additive songs)
    float bandVolume_ = 1, guitarVolume_ = 1;
    int syncOffsetMs_ = 0;
    // Enhanced Options > Audio / Video Calibration (ms, + late): the heard
    // delay moves the judging, the seen delay draws the highway ahead.
    int audioOffsetMs_ = 0, videoOffsetMs_ = 0;
    // GH2's sync offset (options, the lag screen stores -lag) less the
    // calibrated audio delay: the watcher's input offset (+0x2c).
    float calibrationMs() const { return float(syncOffsetMs_ - audioOffsetMs_); }
    // The time the track is drawn at (#69, as gd01): the calibrated audio
    // delay moves the drawing with the judging, so the gems reach the line
    // when they are heard; the video delay draws it that much ahead. GH2's
    // own sync offset moves the judging only, as the original's watcher.
    float trackDrawMs(float t) const { return Player::calibratedDrawMs(t, float(audioOffsetMs_), float(videoOffsetMs_)); }
    double leadInMs_ = kLeadInMs;
    bool fastIntro_ = false;
    // The intro (beginSong): extend_track's song time, sent yet; the
    // controllers live yet, and the frets held while they were not (synced
    // when they come on).
    float extendAtMs_ = float(kTrackExtendMs);
    bool extendSent_ = false, controllersLive_ = false;
    std::array<uint32_t, 2> heldBeforeLive_{};
    // beatmatch set_paused: the players' controllers off, and the frets held
    // meanwhile (synced when they come on again).
    std::array<uint32_t, 2> heldWhileOff_{};
    void beatmatchControllers(bool on);
    // Without the menus: track_panel.dta's intro sounds, played by the program.
    int introSfx_ = 0;
    std::vector<std::pair<std::string, double>> songSfx_;  // UiHost::gameSfx
    std::vector<std::string> sfxHistory_;                   // UiHost::sfxHistory
    // UiHost::introCameraTravel: the camera at the intro's first frame, and
    // the distance from there by song time -2000 ms.
    bool introCamSet_ = false;
    gfx::Vec3 introCam0_{};
    double introCamTravel_ = -1;
    float pendingAwardMs_ = -1e9f;  // without the menus: sp_awarded's time
    // Two players (docs/multiplayer.md): the mode, per player the
    // difficulty, the part (instrument) and the pad (input slot) that plays
    // it; the co-op band and the shared Star Power meter.
    DevMode mode_ = DevMode::Single;
    int slipHits_[2] = {0, 0};
    std::array<int, 2> difficulties_{3, 3};
    std::array<std::string, 2> parts_{"guitar", "guitar"};
    std::array<int, 2> pads_{0, 1};
    std::unique_ptr<Player> player2_;
    std::unique_ptr<Autoplay> bot2_;
    std::unique_ptr<TrackView> track2_;
    std::unique_ptr<BandPerformer> coopBand_;
    StarMeter sharedMeter_;
    bool guitarHeard_ = true;  // face-off / pro face-off: the shared part's channels
    // Face-off: the next gem of player 0's list and the last player_mask
    // sent with active_players_changed (Game +0xb0 / +0xb4, 0x822CFA70).
    size_t activeGem_ = 0;
    int activePlayers_ = 0;
    Player* playerFor(int pad);
    // track_graphics.dta's speed of the difficulty; with two players the
    // mean of theirs (0x826932D0) [C].
    // Enhanced Track Speed and Song Speed on top (speed_options.h scrollSpeed).
    float trackSpeed() const {
        const float base = !player2_ ? rules_.trackSpeed[size_t(difficulty_)]
                                     : (rules_.trackSpeed[size_t(difficulties_[0])] + rules_.trackSpeed[size_t(difficulties_[1])]) * 0.5f;
        return gd::core::speed::scrollSpeed(base, trackFactor_, songSpeed_);
    }
    Autoplay* botFor(const Player* p) { return p == player_.get() ? bot_.get() : bot2_.get(); }
    bool songLost() const { return coopBand_ ? coopBand_->failed() : player_ && player_->failed(); }
    // Development aid: GD02_FAIL_AT=<song ms> fails the song then.
    float failAtMs_ = 1e30f;
    uint64_t failTicks_ = 0;
    bool exploded_ = false;
    // The UI's song: the game events sent so far, the outro, the counts.
    mutable uint64_t frameMaxNs_ = 0;  // the longest frame since frame_mark (GD02-162)
    bool begun_ = false, wonSent_ = false, lostSent_ = false, outroSent_ = false, spReadySent_ = false;
    uint64_t overNs_ = 0, outroAtNs_ = 0;
    float overT_ = 0;
    bool musicPaused_ = false;
    int spPhrases_[2] = {}, spStarted_[2] = {}, streaksBroken_[2] = {};
    float lastT_ = 0;
    // Development aid: GD02_KEYS="<song ms>:<key>,..." (game/key_script.h)
    // plays scripted guitar input in every song, at exact song times.
    KeyScript keys_;
    // The song screen: GH2's own highway and HUD (render/track_view.h,
    // render/hud_view.h), loaded with the first song; gd01's debug highway
    // (render/highway.h) with GD02_DEBUG_HIGHWAY=1, or when GH2's scenes
    // cannot be loaded.
    Highway highway_;
    bool debugHighway_ = false;
    bool trackTried_ = false;
    std::string trackLayout_;
    std::unique_ptr<scene::MiloLibrary> milos_;
    std::unique_ptr<gfx::SceneCache> sceneCache_;
    std::unique_ptr<TrackView> track_;
    std::unique_ptr<HudView> hud_;
    // The venue behind the track (M8): set by the venue code once a venue is
    // loaded; draws the world with the renderer, materials with
    // DrawContext::hdr = `hdr` (GH2's HDR buffer, render/post_fx.h).
    std::function<void(gfx::Renderer& r, bool hdr)> worldDraw_;
    // The venue (game/venue.h, game/world.h, render/venue_view.h): without
    // the menus the song's (venues::forSong, GD02_VENUE), else world_panel's.
    std::unique_ptr<gfx::SceneCache> venueCache_;
    std::unique_ptr<Venue> venue_;
    std::unique_ptr<World> world_;
    std::unique_ptr<VenueView> venueView_;
    // The camera director and the lighting presets (M8 phase 2; game/camera_director.h, game/light_presets.h).
    std::unique_ptr<CameraDirector> director_;
    // The band on stage (M9, game/band.h): made when the song begins in the venue.
    std::unique_ptr<Band> band_;
    // The players' look from the menus (GameSetup), for the band.
    std::array<std::string, 2> bandOutfit_, bandGuitar_, bandSkin_;
    bool encoreCheck_ = false, encoreFx_ = false, campaignFinal_ = false;  // GameSetup's encore state
    std::unique_ptr<LightPresets> lighting_;
    WorldDriver worldDriver_;
    // The Enhanced Options' backdrop (menuBackdrop): a still shot of the
    // second venue with the band caught mid-song (gd01's: a posed band that
    // does not move), through a camera of its own.
    struct Backdrop {
        float simMs = 0;      // the song time run so far (fixed steps)
        bool frozen = false;  // posed: nothing updates any more
        const SongInfo* info = nullptr;
        std::unique_ptr<Song> song;
        WorldDriver driver;
        float fromMs = 0;
        bool framed = false;  // the shot's target and direction are set
        gfx::Vec3 target, dir;
        float dist = 300, spread = 100;
        int lightPart = -1;
    };
    std::unique_ptr<Backdrop> backdrop_;
    // Shown by Enhanced Options; loaded at startup and kept in the menus (a
    // song's venue replaces it), so the screen opens on the next frame.
    bool backdropShown_ = false, backdropDue_ = false;
    bool backdropWarm_ = false;  // drawn once unseen (its textures and programs reach the GPU)
    void loadBackdrop();
    // The Enhanced Options (enhanced.json in the save folder), what is in
    // effect, and the FPS counter's average.
    Json enhanced_ = Json::object();
    // Enhanced > HDR > True HDR: the window's surface (chosen at start) and why it is SDR when it is.
    hdr::Surface hdrSurface_ = hdr::Surface::Sdr;
    std::string hdrReason_, hdrApplied_;
    float hdrWhiteApplied_ = -1, hdrBlackApplied_ = -1;  // the White / Black levels last applied, in nits (#80)
    std::string hdrStatus();
    std::string savedHdrMode();  // enhanced.json's HDR before the window exists
    std::string screenModeApplied_;
    // Export / Load User Files: the dialogs' answers (queued from SDL's
    // callback) and the last result shown by the panel.
    std::mutex dialogMutex_;
    std::vector<std::pair<std::string, std::string>> dialogResults_;
    std::string userFilesStatus_;
    bool fpsCounter_ = false;
    double fps_ = 0;
    uint64_t fpsLastNs_ = 0;
    std::string venuePath_;
    gfx::PostProcState venuePost_;  // the static shot's PostProc (the director's from M8 phase 2)
    bool venuePostOn_ = false;
    // Keyboard, controllers and touch (input/input.h); Start pauses a song.
    Input input_;
    std::vector<InputEvent> actions_;
    bool paused_ = false;
    std::vector<float> flashes_ = std::vector<float>(5, 0.0f);
    double lastFrameMs_ = 0;
    float failMs_ = -1e9f;
    // The menus' music: none, a meta loop or a song's preview.
    enum class Music { None, Menu, Preview, Credits } music_ = Music::None;
    // W12F-11 (#173, #189): a foreign song's preview is opened on a worker
    // (declared after foreignLib_, so it stops before that goes); the song it
    // is for ("" none) and, for the walks, how many were asked for.
    PreviewLoader<std::unique_ptr<AudioSource>> previewLoader_;
    std::string previewWant_;
    int previewAsks_ = 0;
    void pollPreview();
    // GH2's sound effects (audio/synth.h): config/sound.dta's banks, the
    // venue's through the world; made with the game data.
    std::unique_ptr<Synth> synth_;
    float fxVolumeDb_ = 0;  // the options' sound effects volume (dB): {options get_fx_volume}
    bool fxMuted_ = false;  // options set_mute_fx
    // The menus' background sounds while their music plays (MetaMusic,
    // 0x822A23F8 reads config/synth.dta (background_sfx (sequence
    // meta_people) (min_delay_sec 10) (max_delay_sec 20))) [C data]; a
    // uniform delay between the two (0x822A1440) [C]: when the next one is due (s).
    double metaSfxDue_ = -1;
    void metaBackgroundSfx();
};

int App::run() {
    SDL_SetAppMetadata(app::kDisplayName, app::kVersion, app::kAppId);
    Input::prepareSdl();
    if (!SDL_Init(SDL_INIT_VIDEO | SDL_INIT_AUDIO | SDL_INIT_GAMEPAD)) {
        std::fprintf(stderr, "%s: cannot start SDL: %s\n", app::kProgram, SDL_GetError());
        return 2;
    }
    // Development aid: GD02_VIRTUAL_PAD=<vendor>:<product>[:guitar] (hex, e.g.
    // 1430:4748:guitar) plugs in a virtual controller, to test without hardware.
    if (const char* vp = SDL_getenv("GD02_VIRTUAL_PAD")) virtualPad_ = Input::attachVirtualPad(vp);
    inputLog_ = envOn("GD02_INPUTLOG");
    // Enhanced > Graphics Backend (GDCORE-008, render/core_backend.h): local
    // (gd02's OpenGL device) or a gd-engine-core backend, decided before the
    // window: SDL3 GPU and Vulkan need a window made for their API (in the
    // launcher, prepareWindowFor asks it for one). Local and opengl3 keep the
    // OpenGL window.
    debugHighway_ = envOn("GD02_DEBUG_HIGHWAY");
    debugMenu_ = envOn("GD02_DEBUG_MENU");
    if (!options_.walk.empty()) {
        walk_ = std::make_unique<WalkDriver>(options_.walk);
        if (!walk_->known()) {
            std::fprintf(stderr, "%s: unknown walk test '%s' (quickplay, lose, pause, attract, career, back, enhanced, cheats, mouse, gamepads, gamepads_pad, ...)\n", app::kProgram, options_.walk.c_str());
            SDL_Quit();
            return 2;
        }
        debugMenu_ = false;
        prepareWalkDirs();  // before enhanced.json is first read
    }
    // Enhanced > Graphics / Audio Backend: this start's, read once (a change
    // in the menu applies on the next start). Development aid:
    // GD02_AUDIO_BACKEND=<id> overrides the audio one (the walks on each).
    latchStartupBackends();
    SDL_Log("backends: graphics %s, audio %s", startupBackends().graphics.c_str(), startupBackends().audio.c_str());
    {
        std::string audio = startupBackends().audio;
        if (const char* b = SDL_getenv("GD02_AUDIO_BACKEND"); b && *b) audio = b;
        audiodev::setBackend(audio);  // every sound's output (audio/audio_device.h); local is SDL's device
    }
    const gfx::Backend graphicsBackend = gfx::chosenBackend(startupBackends().graphics);
    const bool gpuWindow = graphicsBackend == gfx::Backend::Sdl3 || graphicsBackend == gfx::Backend::Vulkan;
    SDL_WindowFlags baseFlags = SDL_WINDOW_RESIZABLE;
#ifdef __ANDROID__
    baseFlags |= SDL_WINDOW_FULLSCREEN;
#endif
    SDL_WindowFlags flags = baseFlags | gfx::prepareWindowFor(graphicsBackend);  // OpenGL (render/device.h) for local
    // Enhanced > HDR > True HDR: the window's surface is chosen now (render/hdr_output.h).
    // A window or surface that cannot be made with it is made again without (Emulated).
    // The surface probe is local's (an OpenGL context): on the core backends True HDR runs as Emulated.
    hdrReason_ = graphicsBackend != gfx::Backend::Local
                     ? std::string("True HDR is not on the ") + gfx::backendId(graphicsBackend) + " graphics backend yet"
                     : hdr::unsupportedReason();
    const bool trueHdr = savedHdrMode() == "true";
    const bool wantHdr = trueHdr && graphicsBackend == gfx::Backend::Local && hdr::request();
    window_ = SDL_CreateWindow(app::kWindowTitle, int(kScreenW), int(kScreenH), flags);
    if (wantHdr) {
        if (window_) {
            if (SDL_GLContext probe = SDL_GL_CreateContext(window_)) {
                hdrSurface_ = hdr::obtained(hdrReason_);
                SDL_GL_DestroyContext(probe);
            } else {
                hdrReason_ = hdr::failure("no OpenGL context on an HDR surface", SDL_GetError());
            }
        } else {
            hdrReason_ = hdr::failure("no window with an HDR surface", SDL_GetError());
        }
        if (hdrSurface_ == hdr::Surface::Sdr) {
            if (window_) SDL_DestroyWindow(window_);
            hdr::cancel();
            window_ = SDL_CreateWindow(app::kWindowTitle, int(kScreenW), int(kScreenH), flags);
        }
    }
    if (trueHdr)
        SDL_Log("hdr: %s", hdrSurface_ == hdr::Surface::ScRgb ? "scRGB surface (linear, RGBA16F)"
                           : hdrSurface_ == hdr::Surface::Pq  ? "BT.2020 PQ surface"
                                                              : ("unavailable (" + hdrReason_ + "), using Emulated").c_str());
    setAppWindowIcon(window_);
    installDesktopEntry();
    // Touch: window-normalised positions to menu units (the 16:9 picture).
    input_.setTouchToMenu([this](float nx, float ny, float& mx, float& my) {
        int ww = 0, wh = 0;
        SDL_GetWindowSize(window_, &ww, &wh);
        windowToMenu(nx * float(ww), ny * float(wh), mx, my);
    });
    std::string error;
    gfx::setRendererBackend(graphicsBackend);
    bool rendererOk = window_ && canvas_.init(window_, error);
    if (!rendererOk && graphicsBackend != gfx::Backend::Local) {
        // The core backend did not start: local runs instead (rule 2: never a
        // black screen); an SDL3 GPU / Vulkan window is made again for
        // OpenGL first (in the launcher the shim gets its OpenGL window back).
        SDL_Log("graphics backend: %s did not start (%s); using local", gfx::backendId(graphicsBackend), window_ ? error.c_str() : SDL_GetError());
        if (gpuWindow) {
            SDL_Log("graphics backend: %s: making the window again for OpenGL (local)", gfx::backendId(graphicsBackend));
            if (window_) SDL_DestroyWindow(window_);
            window_ = SDL_CreateWindow(app::kWindowTitle, int(kScreenW), int(kScreenH), baseFlags | gfx::prepareWindowFor(gfx::Backend::Local));
            if (window_) setAppWindowIcon(window_);
        }
        gfx::setRendererBackend(gfx::Backend::Local);
        error.clear();
        rendererOk = window_ && canvas_.init(window_, error);
    }
    if (!rendererOk) {
        std::fprintf(stderr, "%s: cannot open the window: %s\n", app::kProgram, window_ ? error.c_str() : SDL_GetError());
        SDL_Quit();
        return 2;
    }
    canvas_.renderer().device().setHdrSurface(int(hdrSurface_));
    if (!mixer_.open(error)) {
        std::fprintf(stderr, "%s: cannot open the audio device: %s\n", app::kProgram, error.c_str());
        canvas_.shutdown();
        SDL_DestroyWindow(window_);
        SDL_Quit();
        return 2;
    }
    // A song from the command line shows the Enhanced Options as they are
    // set (the menus load them again in startUi; a walk test has its own).
    if (!options_.song.empty() && options_.walk.empty()) loadEnhanced();

    // The disc image: the command line's, else the remembered one (or an .iso
    // next to the program); without one, the first screen asks for it.
    const std::string path = options_.dataPath.empty() ? loadRememberedPath() : options_.dataPath;
    if (!path.empty()) loadData(path);
    if ((!options_.song.empty() || walk_) && !data_) {
        std::fprintf(stderr, "%s: %s\n", app::kProgram, dataMessage_.empty() ? "no disc image given" : dataMessage_.c_str());
        running_ = false, exitCode_ = 2;
    } else if (!options_.song.empty()) {
        auto it = std::find_if(songs_.begin(), songs_.end(), [&](const SongInfo& s) { return s.id == options_.song; });
        if (it == songs_.end()) {
            std::fprintf(stderr, "%s: no song '%s' (see the song list without --song)\n", app::kProgram, options_.song.c_str());
            running_ = false, exitCode_ = 2;
        } else if (!startSong(size_t(it - songs_.begin()))) {
            std::fprintf(stderr, "%s: %s\n", app::kProgram, message_.c_str());
            running_ = false, exitCode_ = 2;
        }
    } else if (data_ && !debugMenu_) {
        startUi();
        if (walk_ && !ui_) running_ = false, exitCode_ = 1;
    }

    // GD02_PERF=1: a frame-time breakdown every 2 s (docs/renderer.md).
    const bool perf = envOn("GD02_PERF");
    uint64_t perfStart = SDL_GetTicksNS(), perfMaxNs = 0, perfLimitNs = 0;
    int perfFrames = 0;
    // Development aid (GD02-162, usual-bugs.md "Micro stutter"):
    // GD02_HITCHLOG=<ms> logs every frame whose work took longer, with its
    // screen; the count and the longest print at the end.
    const int hitchMs = SDL_getenv("GD02_HITCHLOG") ? std::atoi(SDL_getenv("GD02_HITCHLOG")) : 0;
    int hitches = 0;
    uint64_t hitchMaxNs = 0;
    if (perf) {
        const gfx::DeviceInfo& di = canvas_.renderer().device().info();
        SDL_Log("perf: %s %s on %s, video driver %s", di.api.c_str(), di.version.c_str(), di.gpu.c_str(), SDL_GetCurrentVideoDriver());
    }
    while (running_) {
        const uint64_t frameStart = SDL_GetTicksNS();
        SDL_Event e;
        while (SDL_PollEvent(&e)) handleEvent(e);
        if (!running_) break;
        if (!data_)
            if (std::string picked = picker_.takePicked(); !picked.empty()) {
                if (loadData(picked) && !debugMenu_) startUi();
            }
        if (synth_) {
            synth_->update();
            metaBackgroundSfx();
        }
        pollUserFiles();  // Enhanced Options > Export / Load User Files' dialogs
        if (ui_) frameUi();
        else if (player_) frameSong();
        else if (!data_) frameNeedData();
        else frameList();
        // Without vsync (e.g. SDL_VIDEO_DRIVER=offscreen) keep to about 250
        // frames a second instead of spinning; gd01's frame limiter comes
        // with its renderer.
        const uint64_t spent = SDL_GetTicksNS() - frameStart;
        frameMaxNs_ = std::max(frameMaxNs_, spent);
        if (hitchMs > 0 && spent > uint64_t(hitchMs) * 1'000'000ull) {
            ++hitches;
            hitchMaxNs = std::max(hitchMaxNs, spent);
            SDL_Log("hitch: %.1f ms on %s%s", double(spent) / 1e6, ui_ ? ui_->currentScreen().c_str() : "-", player_ ? " (song)" : "");
        }
        if (spent < kMinFrameNs) SDL_DelayNS(kMinFrameNs - spent);
        if (perf) {
            const uint64_t now = SDL_GetTicksNS();
            perfMaxNs = std::max(perfMaxNs, now - frameStart);
            perfLimitNs += now - frameStart - spent;
            ++perfFrames;
            if (now - perfStart >= 2'000'000'000ull && perfFrames > 0) logPerf(now - perfStart, perfFrames, perfMaxNs, perfLimitNs);
            if (now - perfStart >= 2'000'000'000ull) perfStart = now, perfFrames = 0, perfMaxNs = perfLimitNs = 0;
        }
    }

    if (hitchMs > 0) SDL_Log("hitches: %d frames over %d ms, the longest %.1f ms", hitches, hitchMs, double(hitchMaxNs) / 1e6);
    // Restart Now as a walk's last step: the walk is over (its checks go on
    // in the restarted game's walk, runApp).
    if (walk_ && ui_ && restart_) walk_->poll(*ui_, double(SDL_GetTicksNS()) / 1e6);
    if (walk_ && ui_) exitCode_ = walk_->finish(*ui_);
    endSong();
    stopMusic();
    unloadVenue();
    dropGameParsers();
    ui_.reset();
    if (synth_)
        SDL_Log("sound effects: %d played (%d voices, %llu started on the device), %d samples decoded in %.0f ms, %d failures",
                synth_->stats().plays, synth_->stats().voices, (unsigned long long)synth_->player().started(), synth_->stats().decoded,
                synth_->stats().decodeMs, synth_->stats().decodeFailures + synth_->stats().unresolved);
    synth_.reset();
    hud_.reset(), track_.reset(), track2_.reset();
    sceneCache_.reset();
    milos_.reset();
    // A controller was used: its report (the save folder) for bug reports.
    if (input_.anyPad() && input_.writeReport()) SDL_Log("controller report: %s", input_.reportPath().c_str());
    input_.close();
    mixer_.close();
    canvas_.shutdown();
    SDL_DestroyWindow(window_);
    SDL_Quit();
    return exitCode_;
}

bool App::loadData(const std::string& path) {
    try {
        auto data = std::make_unique<GameData>(path);
        Rules rules = loadRules(*data);
        std::vector<SongInfo> songs = loadSongs(*data);
        if (songs.empty()) throw std::runtime_error("No songs found in " + path);
        unloadVenue();
        dropGameParsers();
        ui_.reset();
        hud_.reset(), track_.reset(), track2_.reset();
        sceneCache_.reset(), milos_.reset();
        trackTried_ = false;
        synth_.reset();
        data_ = std::move(data), rules_ = rules, songs_ = std::move(songs);
        // Additive songs (GDALL-042): append the songs of the discs the launcher
        // shared (other games the player exposed in the Additive Music tool).
        previewLoader_.cancel();  // it reads the discs being replaced
        previewWant_.clear();
        foreignLib_ = {};
        for (SongInfo& fs : openForeignSongs(options_.extraDiscs, foreignLib_)) songs_.push_back(std::move(fs));
        if (!foreignLib_.discs.empty())
            SDL_Log("additive songs: %zu shared disc(s), %zu songs total", foreignLib_.discs.size(), songs_.size());
        // The sound effects: the banks decode here (all of them: ~0.1 s).
        const uint64_t t0 = SDL_GetTicksNS();
        synth_ = std::make_unique<Synth>();
        for (const auto& p : synth_->loadBanks(*data_)) SDL_Log("sound effects: %s", p.c_str());
        synth_->player().open();
        synth_->setFxVolumeDb(fxVolumeDb_);
        SDL_Log("sound effects: %d banks, %d samples decoded in %.0f ms", int(synth_->banks().size()), synth_->stats().decoded,
                double(SDL_GetTicksNS() - t0) / 1e6);
    } catch (const std::exception& ex) {
        dataMessage_ = ex.what();
        SDL_Log("%s", dataMessage_.c_str());
        return false;
    }
    cursor_ = 0;
    dataMessage_.clear();
    rememberPath(path);
    SDL_Log("%s %s: %d songs from %s", app::kProgram, app::kVersion, int(songs_.size()), data_->description().c_str());
    return true;
}

// GH2's front end: the boot splashes and the intro (unless GD02_SKIP_BOOT=1
// or GD02_SCREEN=<screen>, which opens that screen), then the menus.
void App::startUi() {
    if (walk_) prepareWalkDirs();
    loadEnhanced();
    // A save folder of its own (the walk test, development) holds controllers.json too.
    if (const char* d = SDL_getenv("GD02_SAVE_DIR"); d && *d) {
        std::string dir = d;
        if (dir.back() != '/' && dir.back() != '\\') dir += '/';
        input_.setSaveDir(dir);
    }
    auto ui = std::make_unique<ui::UiManager>(*data_, canvas_, *this, input_);
    std::string error;
    if (!ui->init(error)) {
        SDL_Log("GH2's menus could not start (%s); showing the debug song list", error.c_str());
        message_ = error;
        return;
    }
    ui_ = std::move(ui);
    applyEnhanced();  // the menus' own (Sharper Text and Sprites) now that they exist
    ui_->applyOptions();
    makeGameParsers();
    const char* keys = SDL_getenv("GD02_KEYS");
    menuKeys_ = MenuKeys(keys ? keys : "");
    if (!menuKeys_.valid()) SDL_Log("GD02_KEYS: some menu items were not understood and are ignored");
    std::string screen = SDL_getenv("GD02_SCREEN") ? SDL_getenv("GD02_SCREEN") : "";
    if (screen.empty()) screen = options_.startScreen;  // Restart Now: back on Enhanced Options
    if (walk_) screen = walk_->startScreen();
    const bool skip = envOn("GD02_SKIP_BOOT") || !screen.empty();
    if (envOn("GD02_SKIP_BOOT") && screen.empty()) screen = "splash_screen";
    // Enhanced > Skip Intro (W12F-15, #169): no boot splashes, and the boot's
    // intro movie (intro.wmv on cut_scene_screen) is not played (playMovie): the
    // screen goes on to the title at once.
    skipBootIntro_ = enhancedValue("skip_intro") == "on";
    if (skipBootIntro_ && !skip) SDL_Log("skip intro: the boot splashes skipped");
    ui_->start(skip || skipBootIntro_, screen);
    loadBackdrop();  // Enhanced Options' backdrop, ready before the menus show
    uiStartMs_ = double(SDL_GetTicksNS()) / 1e6;
}

bool App::loadSong(const SongInfo& info, int difficulty, bool autoplay, float band, float guitar, bool fastIntro) {
    endSong();
    stopMusic();
    mixer_.setVolumeDb(0);
    try {
        // Additive songs: a foreign song's chart comes from its own game's
        // reader, not GH2's disc (GDALL-042). A hover preview still being
        // opened is not wanted any more (and reads those discs).
        previewLoader_.cancel();
        previewWant_.clear();
        song_ = std::make_unique<Song>(info.foreign() ? loadForeignChart(foreignLib_, info) : loadChart(*data_, info, rules_));
        difficulty_ = std::clamp(difficulty, 0, kDifficultyCount - 1);
        // Without the menus: GD02_MODE (with the menus gameLoad set the mode).
        if (!ui_) {
            mode_ = devMode();
            difficulties_ = {difficulty_, difficulty_};
            if (const char* d2 = SDL_getenv("GD02_DIFF2")) difficulties_[1] = std::clamp(std::atoi(d2), 0, kDifficultyCount - 1);
            parts_ = {"guitar", "guitar"};
            if (mode_ == DevMode::Coop) {
                // The second instrument the song has (song_provider get_instrument 1).
                const SongAudio& a = info.coopAudio ? *info.coopAudio : info.audio;
                parts_[1] = a.tracks.count("bass") ? "bass" : a.tracks.count("rhythm") ? "rhythm" : "guitar";
                if (const char* ps = SDL_getenv("GD02_PARTS")) {
                    const std::string v = ps;
                    const size_t comma = v.find(',');
                    if (comma != std::string::npos) parts_ = {v.substr(0, comma), v.substr(comma + 1)};
                }
            }
            pads_ = {0, 1};
        }
        difficulties_[0] = difficulty_;
        const bool coop = mode_ == DevMode::Coop, two = twoPlayers(mode_);
        // Co-op plays the song_coop block's audio (modes.dta song_block) when
        // the song has one, else the song's [I: the fallback].
        // Practice's song_block: song, or song_coop for the bass / rhythm
        // part (modes.dta; 0x822AF468 uses song_practice_N only to rewrite
        // the paths of downloaded songs) [C].
        const bool coopBlock = coop || (mode_ == DevMode::Practice && songBlock_ == "song_coop");
        const SongAudio& audio = coopBlock && info.coopAudio ? *info.coopAudio : info.audio;
        audio_ = &audio;
        if (info.foreign()) {  // its audio comes from the foreign reader, not a disc mogg
            pendingStream_ = loadForeignAudio(foreignLib_, info);
            if (!pendingStream_) throw std::runtime_error("foreign song audio could not be opened");
        } else {
            pendingStream_ = std::make_unique<VorbisStream>(data_->read(audio.moggPath));
        }
        // Face-off players own the face-off sections' gems: the parser fills
        // player_mask only with separate_parts and two players (0x823450B0)
        // [C]; the others play every gem.
        const bool faceOff = mode_ == DevMode::FaceOff;
        // One player plays the guitar, except in practice (practice_selpart: the guitar or the bass).
        const Part part0 = two || mode_ == DevMode::Practice ? partFor(*song_, parts_[0], coopBlock) : Part::Guitar;
        const Part part1 = partFor(*song_, parts_[1], coop);
        // Two players never fail on their own meters: competitive modes
        // cannot fail, a co-op player cannot end the game (0x822C6B98); the
        // co-op band's meter does (game/band_performer.h) [C].
        // Enhanced Options > No Fail Mode (as --no-fail). The tutorials
        // (modes.dta crowd_rating_active FALSE) never fail either: a lesson
        // played badly went to lose_screen, the song wound down (#123) [C].
        const bool noFail = options_.noFail || enhancedValue("no_fail") == "on" || autoplay || mode_ != DevMode::Single ||
                            !crowdRatingActive_;
        const ScoreConfig* config = coop ? &rules_.coop : &rules_.solo;  // modes.dta score_config
        // The watcher follows the device that acted last: a guitar or the
        // keyboard strums, a gamepad's frets strum (GH2's joypad_guitar).
        // Two players: each the watcher of the controller in its pad's slot
        // (GH2's beatmatch controller type per player, 0x822B3C50): a
        // joypad_guitar type is the joypad watcher.
        auto modeOfPad = [&](int pad) {
            for (const Input::Device& d : input_.devices())
                if (d.player == pad && d.id != "touch" && (d.id != "keyboard" || input_.padConnected(pad)))
                    if (input_.gh2Type(d.id).find("joypad") != std::string::npos) return ControllerMode::Joypad;
            return ControllerMode::Guitar;
        };
        songSpeed_ = mode_ == DevMode::Practice ? 1.0 : gd::core::speed::songSpeed(enhancedValue("song_speed"));
        trackFactor_ = float(gd::core::speed::trackSpeedFactor(enhancedValue("track_speed")));
        playRules_ = rules_;
        playRules_.slopMs = gd::core::speed::slopMs(rules_.slopMs, songSpeed_);
        if (!gd::core::speed::isNormalSpeed(songSpeed_) || trackFactor_ != 1.0f)
            SDL_Log("song speed %.0f %%, track speed x%.2f, hit window %.0f ms", songSpeed_ * 100, double(trackFactor_), double(playRules_.slopMs));
        player_ = std::make_unique<Player>(*song_, part0, static_cast<Difficulty>(difficulties_[0]), playRules_,
                                           two ? modeOfPad(pads_[0]) : input_.lastMode(), noFail, faceOff ? 0 : -1, config);
        player_->setCalibrationMs(calibrationMs());
        player_->setBigNotes(song_->bigNotes[size_t(part0)]);
        if (part0 == Part::Bass) player_->setBassRanges(song_->bassRanges);
        player_->setForgivingHopos(enhancedValue("hopo_mode") == "forgiving");
        player_->setEasyChords(enhancedValue("easy_chords") == "on");
        bot_ = autoplay ? std::make_unique<Autoplay>(player_->chart(), faceOff ? 0 : -1) : nullptr;
        player2_.reset(), bot2_.reset(), coopBand_.reset();
        sharedMeter_ = {};
        guitarHeard_ = true;
        activeGem_ = 0, activePlayers_ = 0;
        if (two) {
            player2_ = std::make_unique<Player>(*song_, part1, static_cast<Difficulty>(difficulties_[1]), playRules_, autoplay || !ui_ ? ControllerMode::Guitar : modeOfPad(pads_[1]),
                                                true, faceOff ? 1 : -1, config);
            player2_->setNumber(1);
            player2_->setCalibrationMs(calibrationMs());
            player2_->setBigNotes(song_->bigNotes[size_t(part1)]);
            if (part1 == Part::Bass) player2_->setBassRanges(song_->bassRanges);
            player2_->setForgivingHopos(enhancedValue("hopo_mode") == "forgiving");
            player2_->setEasyChords(enhancedValue("easy_chords") == "on");
            // Without the menus the second player always autoplays.
            if (autoplay || !ui_) bot2_ = std::make_unique<Autoplay>(player2_->chart(), faceOff ? 1 : -1);
            normaliseScores(*player_, *player2_);
            if (coop) {
                // The band (0x822C9E80): its crowd at the harder difficulty,
                // the easier player's targets mapped onto it; one meter.
                coopBand_ = std::make_unique<BandPerformer>(*song_, rules_, static_cast<Difficulty>(difficulties_[0]),
                                                            static_cast<Difficulty>(difficulties_[1]), info.id);
                linkCoop(*player_, *player2_, *coopBand_, sharedMeter_);
            }
        }
        failAtMs_ = SDL_getenv("GD02_FAIL_AT") ? float(std::atof(SDL_getenv("GD02_FAIL_AT"))) : 1e30f;
        // Development aid: GD02_END_AT=<song ms> ends (wins) the song early.
        if (const char* e = SDL_getenv("GD02_END_AT")) song_->endMs = std::min(song_->endMs, float(std::atof(e)));
        if (walk_) {
            song_->endMs = std::min(song_->endMs, walk_->songEndMs());
            failAtMs_ = std::min(failAtMs_, walk_->songFailMs());
        }
        failTicks_ = 0;
        exploded_ = false;
        setupPractice();
        loadGameParsers(audio);
        // Development aid: GD02_LEFTY=1 (player 1), 2 (player 2) or 12 (both)
        // turns on the lefty flip (the options' lefty in the menus).
        if (const char* l = SDL_getenv("GD02_LEFTY")) input_.setLefty(SDL_strchr(l, '1') != nullptr, SDL_strchr(l, '2') != nullptr);
        // GD02_KEYS: with the menus, only its "s<song ms>:" items play in the song.
        const char* k = SDL_getenv("GD02_KEYS");
        keys_ = KeyScript(walk_ && !walk_->songKeys().empty() ? walk_->songKeys() : ui_ ? MenuKeys::songItems(k ? k : "") : (k ? k : ""));
        if (!keys_.valid()) SDL_Log("GD02_KEYS: some items were not understood and are ignored");
        SDL_Log("%s (%s): %d Hz, %d channels, %d %s gems, hopo_threshold %d", info.id.c_str(), info.name.c_str(),
                pendingStream_->sampleRate(), pendingStream_->channels(), int(player_->chart().gems.size()),
                difficultyName(static_cast<Difficulty>(difficulty_)), hopoThreshold(info.audio, rules_));
        if (player2_)
            SDL_Log("two players (%s): %s %s / %s %s, %d / %d gems, normalisation %.4f / %.4f",
                    mode_ == DevMode::Coop ? "co-op" : mode_ == DevMode::FaceOff ? "face-off" : "pro face-off", parts_[0].c_str(),
                    difficultyName(static_cast<Difficulty>(difficulties_[0])), parts_[1].c_str(),
                    difficultyName(static_cast<Difficulty>(difficulties_[1])), int(player_->chart().gems.size()),
                    int(player2_->chart().gems.size()), double(player_->normalisation()), double(player2_->normalisation()));
    } catch (const std::exception& ex) {
        message_ = info.id + ": " + ex.what();
        SDL_Log("%s", message_.c_str());
        player_.reset(), bot_.reset(), song_.reset(), pendingStream_.reset();
        return false;
    }
    bandVolume_ = band, guitarVolume_ = guitar;
    mixer_.setPartVolumes(band, guitar);
    // The lead-in until beginSong times GH2's intro clock.
    fastIntro_ = fastIntro;
    leadInMs_ = kLeadInMs;
    extendAtMs_ = float(kTrackExtendMs);
    info_ = &info;
    begun_ = wonSent_ = lostSent_ = outroSent_ = spReadySent_ = false;
    musicPaused_ = false;
    spPhrases_[0] = spPhrases_[1] = spStarted_[0] = spStarted_[1] = streaksBroken_[0] = streaksBroken_[1] = 0;
    paused_ = false;
    lastT_ = float(-leadInMs_);
    std::fill(flashes_.begin(), flashes_.end(), 0.0f);
    lastFrameMs_ = -leadInMs_;
    failMs_ = -1e9f;
    if (prepareTrack()) {
        track_->reset(extendAtMs_);
        track_->setLefty(input_.lefty(0));
        if (track2_) track2_->reset(extendAtMs_), track2_->setLefty(input_.lefty(1));
        // The players' track surfaces (render/track_view.h setSurface).
        const std::string surfaceMode = !gh2Mode_.empty() ? gh2Mode_ : "quickplay";
        track_->setSurface(*data_, surfaceMode, bandOutfit_[0], info.id);
        if (track2_) track2_->setSurface(*data_, surfaceMode, bandOutfit_[1], info.id);
        hud_->reset(extendAtMs_);
    }
    // The venue: without the menus the song's (its quickplay venue or career
    // tier, GD02_VENUE overrides); with them world_panel loads it (worldLoad).
    if (!ui_ && !debugHighway_) {
        const std::string v = venues::fromEnv().empty() ? venues::forSong(*data_, info) : venues::fromEnv();
        const VenueVariant var = mode_ == DevMode::FaceOff || mode_ == DevMode::ProFaceOff ? VenueVariant::Mp
                                 : mode_ == DevMode::Coop                          ? VenueVariant::Coop
                                                                                   : VenueVariant::Single;
        loadVenue(v, var);
    }
    if (!band_ && song_ && info_) startBand(*info_, *song_);
    worldDriver_ = WorldDriver(!ui_);
    worldDriver_.reset(float(-leadInMs_));
    return true;
}

// The tutorial's voice-over: the .mogg decoded whole (mono, a few seconds)
// and played as one sound effect voice at its rate.
bool App::playVoice(const std::string& path, float volumeDb) {
    stopVoice();
    if (!synth_ || !data_ || !data_->exists(path)) return false;
    try {
        VorbisStream stream(data_->read(path));
        auto pcm = std::make_shared<SfxPcm>();
        pcm->rate = stream.sampleRate();
        const int ch = std::max(1, stream.channels());
        std::vector<std::vector<float>> buf(size_t(ch), std::vector<float>(4096));
        std::vector<float*> ptrs(static_cast<size_t>(ch));
        for (int c = 0; c < ch; ++c) ptrs[size_t(c)] = buf[size_t(c)].data();
        for (int n; (n = stream.decode(ptrs.data(), 4096)) > 0;) pcm->samples.insert(pcm->samples.end(), buf[0].begin(), buf[0].begin() + n);
        voiceEndMs_ = double(SDL_GetTicksNS()) / 1e6 + double(pcm->samples.size()) * 1000.0 / std::max(1, pcm->rate);
        SfxPlayer::Params p;
        p.gain = volumeDb <= -96.0f ? 0.0f : std::pow(10.0f, volumeDb / 20.0f);
        p.stream = true;  // a stream: the game's pause leaves it (tutorial_32 / _33 end paused on their voice-over)
        voice_ = synth_->player().isOpen() ? synth_->player().play(pcm, p) : 0;
        return true;
    } catch (const std::exception& e) {
        SDL_Log("%s: %s", path.c_str(), e.what());
        return false;
    }
}

bool App::voicePlaying() {
    if (synth_ && synth_->player().isOpen()) return voice_ && synth_->player().playing(voice_);
    return double(SDL_GetTicksNS()) / 1e6 < voiceEndMs_;
}

void App::pauseVoice(bool paused) {
    if (voice_ && synth_) synth_->player().setVoicePaused(voice_, paused);
}

void App::stopVoice() {
    if (voice_ && synth_) synth_->player().stop(voice_);
    voice_ = 0, voiceEndMs_ = 0;
}

// The practice sections of a song (UiHost::songSections, PS2 0x0011b678).
std::vector<UiHost::Section> App::songSections(const std::string& songId, const std::string& part, int difficulty, Section& full) {
    std::vector<Section> out;
    auto it = std::find_if(songs_.begin(), songs_.end(), [&](const SongInfo& s) { return s.id == songId; });
    if (it == songs_.end()) return out;
    Song song;
    try {
        song = loadChart(*data_, *it, rules_);
    } catch (const std::exception& e) {
        SDL_Log("%s: %s", songId.c_str(), e.what());
        return out;
    }
    const TempoMap& tm = song.tempo;
    const int endTick = int(tm.msToTick(song.endMs));
    full.startTick = 0, full.endTick = endTick, full.startMs = 0, full.endMs = song.endMs, full.hasGems = true;
    for (const SongEvent& e : song.events)
        if (e.text.rfind("section ", 0) == 0) {
            if (!out.empty()) out.back().endTick = e.tick, out.back().endMs = e.ms;
            Section sec;
            sec.name = e.text.substr(8);
            sec.startTick = e.tick, sec.startMs = e.ms;
            sec.endTick = endTick, sec.endMs = song.endMs;
            out.push_back(sec);
        }
    const Chart& chart = song.chart(partFor(song, part, false), static_cast<Difficulty>(std::clamp(difficulty, 0, kDifficultyCount - 1)));
    for (Section& sec : out)
        for (const Gem& g : chart.gems)
            if (g.tick >= sec.startTick && g.tick < sec.endTick) {
                sec.hasGems = true;
                break;
            }
    return out;
}

// Practice (PS2 0x00106840) [C]: the clock starts one measure before the
// start section's measure (FUN_002cccc0: measure m - 1, beat 0); in the
// first measure four beats before 0 [I: the PS2's -4 x a time at tick 0];
// practice_end comes at the end section's end, and the player counts the
// gems of the sections only (+0xf0 / +0xf4), the ones before the clock's
// start skipped.
void App::setupPractice() {
    practiceEndSent_ = false;
    practiceStartMs_ = 0, practiceEndMs_ = 1e30f;
    if (mode_ != DevMode::Practice || !song_ || !player_) return;
    const TempoMap& tm = song_->tempo;
    const int startTick = std::max(0, practiceStartTick_);
    const int endTick = practiceEndTick_ >= 0 ? practiceEndTick_ : int(tm.msToTick(song_->endMs));
    const float sectionMs = float(tm.tickToMs(startTick));
    std::vector<float> measures;
    for (const BeatLine& b : song_->beats)
        if (b.measure) measures.push_back(b.ms);
    size_t m = 0;
    while (m + 1 < measures.size() && measures[m + 1] <= sectionMs + 0.5f) ++m;
    const float beatMs = float(tm.tickToMs(tm.division()) - tm.tickToMs(0));
    practiceStartMs_ = m >= 1 ? measures[m - 1] : -4.0f * beatMs;
    practiceEndMs_ = std::min(song_->endMs, float(tm.tickToMs(endTick)));
    const auto& gems = player_->chart().gems;
    int first = 0;
    while (first < int(gems.size()) && gems[size_t(first)].ms < practiceStartMs_) ++first;
    player_->setPracticeRange(first, startTick, endTick);
    SDL_Log("practice: %.0f%% (%s), ticks %d..%d, the clock from %.0f ms, practice_end at %.0f ms", double(practiceSpeed_) * 100,
            audio_ ? audio_->moggPath.c_str() : "?", startTick, endTick, double(practiceStartMs_), double(practiceEndMs_));
}

void App::makeGameParsers() {
    if (!ui_ || gameParsers_) return;
    Interp& in = ui_->interp();
    gameParsers_ = std::make_unique<MidiParserSet>(in, *data_, std::vector<std::string>{"click_parser"});
    // events_parser: type 3 (echo) on EVENTS (0x0023d768) [C].
    eventsParserDef_ = parseDtaText("(events_parser (type echo) (track_name EVENTS))");
    if (!eventsParserDef_.children.empty()) {
        eventsParser_ = std::make_unique<MidiParser>("events_parser", eventsParserDef_.children[0]);
        in.registerObject(eventsParser_.get());
    }
}

void App::dropGameParsers() {
    if (eventsParser_ && ui_) ui_->interp().unregisterName("events_parser", eventsParser_.get());
    eventsParser_.reset();
    gameParsers_.reset();
}

void App::loadGameParsers(const SongAudio& audio) {
    if (!ui_ || !song_) return;
    try {
        const MidiFile midi = parseMidi(data_->read(audio.midiPath));
        if (gameParsers_) gameParsers_->load(midi, song_.get());
        if (eventsParser_) eventsParser_->load(ui_->interp(), midi, song_.get());
    } catch (const std::exception& e) {
        SDL_Log("game parsers: %s", e.what());
    }
}

// Practice's background channels (0x822CE830, 0x823347B8) [C]: silent below
// 100% (unless the dev cheat $stretch_bg, cheats.dta "Stretch Background"),
// always practice_attenuation down (beatmatcher.dta, 7.5).
float App::practiceBackgroundDb() const {
    if (!ui_) return -7.5f;
    Interp& in = ui_->interp();
    if (practiceSpeed_ < 1.0f && !in.var("stretch_bg").truthy()) return -96.0f;
    const DataNode* bm = ui_->bootTree() ? ui_->bootTree()->find("beatmatcher") : nullptr;
    const DataNode* audio = bm ? bm->find("audio") : nullptr;
    const DataNode* att = audio ? audio->find("practice_attenuation") : nullptr;
    return att && att->children.size() > 1 ? -att->floatAt(1) : -7.5f;
}

void App::beginSong() {
    if (!pendingStream_ || !info_) return;
    // GamePanel's start (0x822CCA60): the intro clock from the INTRO shot's
    // length (CamShot +0xf0 = every keyframe's duration + blend, frames at
    // 30 a second, 0x82226630) [C].
    double startMs = kTrackExtendMs;
    if (!fastIntro_ && director_)
        if (const scene::CamShot* shot = director_->drawShot({encoreFx_ ? "INTRO_ENCORE" : "INTRO"}))
            startMs = std::min(-double(shot->lengthFrames()) / 30.0 * 1000.0, 0.0);
    // Practice (0x00106840): the clock starts at the practice start (no
    // intro: skip_intro, the track already out).
    const bool practice = mode_ == DevMode::Practice;
    if (practice) startMs = practiceStartMs_;
    leadInMs_ = std::max(0.0, -startMs);
    extendAtMs_ = float(std::max(startMs, kTrackExtendMs));
    if (skipIntro_) extendAtMs_ = float(startMs) - 10000.0f;
    extendSent_ = skipIntro_;
    controllersLive_ = false;
    heldBeforeLive_ = {};
    heldWhileOff_ = {};
    introSfx_ = 0;
    songSfx_.clear();
    introCamSet_ = false;
    introCamTravel_ = -1;
    lastT_ = float(startMs);
    lastFrameMs_ = startMs;
    if (track_ && hud_) {
        track_->reset(extendAtMs_);
        if (track2_) track2_->reset(extendAtMs_);
        hud_->reset(extendAtMs_);
    }
    worldDriver_.reset(float(startMs));
    // The world's clock moves to the intro clock now: with the menus
    // intro_start_msg follows at once and the world picks the INTRO shot,
    // which must start at this time, not at the previous clock.
    if (world_) world_->setClock(startMs / 1000.0, startMs / 500.0);
    SDL_Log("intro: the song clock starts at %.0f ms, the track extends at %.0f ms", startMs, double(extendAtMs_));
    mixer_.setSpeed(1);
    const SongAudio& audio = *audio_;
    // Practice: the song's own mogg (the _p85.. of songs.dta are not on the
    // disc) played at the speed from the start's place in it, the song
    // clock at the speed (set_music_speed: every channel voice as a
    // playback ratio, 0x826A22B8, and the clock, 0x822E1DF8) [C], so the
    // pitch drops: no pitch shift on the stream, none of the pitch_correct
    // keys in the executable [C] (GD02-034).
    const double speed = practice ? double(practiceSpeed_) : 1.0;
    if (startMs > 0) pendingStream_->seek(uint64_t(startMs / 1000.0 * pendingStream_->sampleRate()));
    // The channels of the part played are the player's track; the others the background (0x82336910) [C].
    const std::array<std::string, 2> practicePart{parts_[0], parts_[0]};
    mixer_.setBackgroundDb(practice ? practiceBackgroundDb() : 0.0f);
    mixer_.play(std::move(pendingStream_),
                mixerTracks(audio, player2_ ? &parts_ : practice ? &practicePart : nullptr), leadInMs_);
    mixer_.setSpeed(float(speed));
    mixer_.setClock(speed, std::max(0.0, startMs));
    // Enhanced Song Speed (GDALL-053): the pitch kept; practice has its own speed.
    if (!practice && !gd::core::speed::isNormalSpeed(songSpeed_)) mixer_.setTempo(songSpeed_);
    // beatmatch set_paused before the game began (the tutorials' lessons
    // start with it paused: tut_script enters after the game panel).
    if (musicPaused_ || paused_) mixer_.setPaused(true);
    gameBeat_ = 0;
    if (song_)
        while (gameBeat_ < song_->beats.size() && song_->beats[gameBeat_].ms < startMs) ++gameBeat_;
    if (startMs > 0 && song_) {
        const double beat = song_->tempo.msToTick(startMs) / std::max(1, song_->tempo.division());
        if (gameParsers_)
            for (const auto& p : gameParsers_->parsers()) p->skipTo(beat);
        if (eventsParser_) eventsParser_->skipTo(beat);
    }
    input_.setInGame(true);
    begun_ = true;
    // A song starts without a shot's PostProc or depth of field (rnd reset_postproc).
    canvas_.renderer().post().reset();
    canvas_.renderer().post().clearDof();
    // Without the menus the world starts here (world_panel enter otherwise).
    if (!ui_ && world_) world_->start(mode_ != DevMode::Single);
}

bool App::startSong(size_t index) {
    if (!loadSong(songs_[index], difficulty_, options_.autoplay, 1, 1, false)) return false;
    beginSong();
    return true;
}

// GH2's track and HUD scenes, loaded once (with the first song). On failure
// the debug highway stands in.
bool App::prepareTrack() {
    if (debugHighway_) return false;
    // The layout follows the mode: one track and hud_sp, or two tracks and
    // hud_vs / hud_coop (loaded again when the mode changes).
    const std::string layout = std::string(hudFile(mode_)) + (twoPlayers(mode_) ? ":2" : ":1");
    if (trackTried_ && (!track_ || !hud_ || layout == trackLayout_)) return track_ && hud_;
    trackTried_ = true;
    trackLayout_ = layout;
    const uint64_t start = SDL_GetTicksNS();
    try {
        if (!milos_) milos_ = std::make_unique<scene::MiloLibrary>(*data_);
        if (!sceneCache_) sceneCache_ = std::make_unique<gfx::SceneCache>(canvas_.renderer().device());
        // One player: track_panel_1p; two: track_panel_2p's two tracks.
        const bool two = twoPlayers(mode_);
        auto track = std::make_unique<TrackView>();
        track->load(*data_, *milos_, two ? 0 : -1);
        std::unique_ptr<TrackView> track2;
        if (two) {
            track2 = std::make_unique<TrackView>();
            track2->load(*data_, *milos_, 1);
        }
        auto hud = std::make_unique<HudView>();
        hud->load(*data_, *milos_, hudFile(mode_));
        track_ = std::move(track), track2_ = std::move(track2), hud_ = std::move(hud);
    } catch (const std::exception& ex) {
        SDL_Log("GH2's track or HUD could not be loaded (%s); using the debug highway", ex.what());
        track_.reset(), track2_.reset(), hud_.reset(), sceneCache_.reset(), milos_.reset();
        return false;
    }
    SDL_Log("track and HUD loaded in %.0f ms", double(SDL_GetTicksNS() - start) / 1e6);
    return true;
}

void App::endSong() {
    if (!player_) return;
    input_.setTouchLanes(0, {}), input_.setTouchLanes(1, {});  // no lanes for the fingers until the next song
    SDL_Log("%s: score %d, %d/%d notes, longest streak %d%s (audio underruns: %lld frames)", info_->id.c_str(),
            player_->score(), player_->notesHit(), int(player_->chart().gems.size()), player_->longestStreak(),
            player_->failed() ? ", failed" : "", static_cast<long long>(mixer_.underruns()));
    if (player2_)
        SDL_Log("player 2: score %d, %d/%d notes, longest streak %d", player2_->score(), player2_->notesHit(),
                int(player2_->chart().gems.size()), player2_->longestStreak());
    if (coopBand_)
        SDL_Log("band: score %d, %d stars, longest streak %d%s", coopBand_->score(), coopBand_->stars(), coopBand_->longestStreak(),
                coopBand_->failed() ? ", failed" : "");
    mixer_.setPaused(false);
    mixer_.setSpeed(1);
    mixer_.setVolumeDb(0);
    mixer_.setBackgroundDb(0);
    mixer_.stop();
    band_.reset();
    if (gameParsers_)
        for (const auto& p : gameParsers_->parsers()) p->load(ui_->interp(), MidiFile{});
    if (eventsParser_) eventsParser_->load(ui_->interp(), MidiFile{});
    audio_ = nullptr;
    bot_.reset(), player_.reset(), bot2_.reset(), player2_.reset(), coopBand_.reset(), song_.reset(), pendingStream_.reset();
    info_ = nullptr;
    input_.setInGame(false);
    paused_ = false;
    begun_ = false;
    if (!options_.song.empty()) running_ = false;  // --song: one song, then quit
}

void App::handleEvent(const SDL_Event& e) {
    if (e.type == SDL_EVENT_QUIT) {
        running_ = false;
        return;
    }
    // A text entry takes typed letters, space and backspace (GH2's key message,
    // 0x82143880). The digits stay the frets, the Enter and Escape their menu keys.
    if (ui_ && e.type == SDL_EVENT_KEY_DOWN && !e.key.repeat && ui_->textEntryFocused()) {
        const SDL_Keycode k = e.key.key;
        if ((k >= SDLK_A && k <= SDLK_Z) || k == SDLK_SPACE || k == SDLK_BACKSPACE) {
            ui_->typeKey(k == SDLK_BACKSPACE ? 8 : int(k));
            return;
        }
    }
    // GH2's developer keyboard cheats (Enhanced, GD02-045): a key not bound
    // to a keyboard control runs its cheats.dta entry.
    if (ui_ && e.type == SDL_EVENT_KEY_DOWN && !e.key.repeat && !ui_->textEntryFocused() && enhancedValue("dev_key_cheats") == "on") {
        bool bound = false;
        for (const auto& srcs : input_.bindings("keyboard"))
            for (const Input::Source& s : srcs) bound = bound || (s.kind == Input::Source::Kind::Key && s.index == int(e.key.key));
        int code = -1;
        if (e.key.key >= SDLK_F1 && e.key.key <= SDLK_F12) code = 401 + int(e.key.key - SDLK_F1);
        else if (const SDL_Keycode c = SDL_GetKeyFromScancode(e.key.scancode, e.key.mod, false); c >= 32 && c < 127) code = int(c);
        if (!bound && code >= 0 && ui_->keyCheat(code)) return;
    }
    if (e.type == SDL_EVENT_WINDOW_HDR_STATE_CHANGED && canvas_.renderer().ready()) {  // HDR on / off, paper white, headroom
        canvas_.renderer().device().hdrStateChanged();
        return;
    }
    actions_.clear();
    input_.handle(e, actions_);  // always: it opens the controllers as they connect
    if (!data_) {
        // The first screen: a click, a tap, Enter or a gamepad's A opens the
        // file dialog; a disc image dropped onto the window is used at once.
        if (e.type == SDL_EVENT_DROP_FILE && e.drop.data) {
            if (loadData(e.drop.data) && !debugMenu_) startUi();
        } else if ((e.type == SDL_EVENT_MOUSE_BUTTON_DOWN && e.button.button == SDL_BUTTON_LEFT && e.button.which != SDL_TOUCH_MOUSEID) ||
                   e.type == SDL_EVENT_FINGER_UP ||
                   (e.type == SDL_EVENT_KEY_DOWN && !e.key.repeat && (e.key.key == SDLK_RETURN || e.key.key == SDLK_KP_ENTER)) ||
                   (e.type == SDL_EVENT_GAMEPAD_BUTTON_DOWN && e.gbutton.button == SDL_GAMEPAD_BUTTON_SOUTH)) {
            picker_.open(window_);
        } else if (e.type == SDL_EVENT_KEY_DOWN && (e.key.key == SDLK_ESCAPE || e.key.key == SDLK_AC_BACK)) {
            running_ = false;
        }
        return;
    }
    if (e.type == SDL_EVENT_DROP_FILE && e.drop.data && !player_ && !ui_) {  // another disc image
        loadData(e.drop.data);
        message_ = dataMessage_;
        return;
    }
    // A click or tap skips the boot splashes, like a button (gd01's logos).
    if (ui_ && ui_->inSplashes() &&
        ((e.type == SDL_EVENT_MOUSE_BUTTON_DOWN && e.button.which != SDL_TOUCH_MOUSEID) || e.type == SDL_EVENT_FINGER_UP)) {
        ui_->buttonDown(ui::kPad_Start, 0);
        ui_->buttonUp(ui::kPad_Start, 0);
    } else if (ui_ && (e.type == SDL_EVENT_MOUSE_MOTION || e.type == SDL_EVENT_MOUSE_BUTTON_DOWN) && e.motion.which != SDL_TOUCH_MOUSEID) {
        // Mouse support (gd01's): hovering focuses (only while the window has
        // the input focus), a left click selects, a right click goes back.
        const bool click = e.type == SDL_EVENT_MOUSE_BUTTON_DOWN;
        if (enhancedValue("mouse") == "off") return;  // Enhanced Options > Enable Mouse Selection
        if (click && e.button.button != SDL_BUTTON_LEFT && e.button.button != SDL_BUTTON_RIGHT) return;
        if (!click && !(SDL_GetWindowFlags(window_) & SDL_WINDOW_INPUT_FOCUS)) return;
        const float wx = click ? e.button.x : e.motion.x, wy = click ? e.button.y : e.motion.y;
        int ww = 0, wh = 0;
        SDL_GetWindowSize(window_, &ww, &wh);
        if (ww <= 0 || wh <= 0) return;
        float mx = 0, my = 0;
        windowToMenu(wx, wy, mx, my);
        if (menuMouseAllowed()) mouseMovedMs_ = double(SDL_GetTicksNS()) / 1e6;
        menuMouse(mx, my, !click ? 0 : e.button.button == SDL_BUTTON_LEFT ? 1 : 3);
    } else if (ui_ && e.type == SDL_EVENT_MOUSE_BUTTON_UP && e.button.button == SDL_BUTTON_LEFT && e.button.which != SDL_TOUCH_MOUSEID) {
        ui_->mouseUp();  // a dragged scrollbar lets go (W12F-12)
    } else if (ui_ && e.type == SDL_EVENT_MOUSE_WHEEL && e.wheel.which != SDL_TOUCH_MOUSEID && e.wheel.y != 0 && enhancedValue("mouse") != "off") {
        if (menuMouseAllowed()) mouseMovedMs_ = double(SDL_GetTicksNS()) / 1e6;
        menuWheel(e.wheel.y > 0 ? -1 : 1);
    } else if (e.type == SDL_EVENT_KEY_DOWN || e.type == SDL_EVENT_GAMEPAD_BUTTON_DOWN) {
        mouseMovedMs_ = -1e9;  // a key or a button hides the pointer
        // A gamepad's yellow Y button on the main menu: GAMEPADS (its yellow
        // fret, RB, does it through the menus too).
        if (ui_ && e.type == SDL_EVENT_GAMEPAD_BUTTON_DOWN && e.gbutton.button == SDL_GAMEPAD_BUTTON_NORTH && input_.joypadDevice(e.gbutton.which))
            ui_->yellowButton();
    }
    // A tap in the menus is a click where it landed (Input::takeMenuTaps).
    for (auto [tx, ty] : input_.takeMenuTaps()) menuMouse(tx, ty, 1);
    for (const InputEvent& a : actions_) {
        if (inputLog_) SDL_Log("input: %s %s player %d%s", actionName(a.action), a.down ? "down" : "up", a.player, a.joypad ? " (joypad)" : "");
        handleAction(a);
    }
}

bool App::menuMouseAllowed() const {
    // Not while a song is being played (the pause menu takes it again).
    return ui_ && !ui_->inSplashes() && !input_.inGame();
}

void App::menuMouse(float x, float y, int button) {
    if (!menuMouseAllowed()) return;
    if (button == 3) {  // right click: back, as the red fret
        ui_->buttonDown(ui::kPad_Tri, 0);
        ui_->buttonUp(ui::kPad_Tri, 0);
        return;
    }
    ui_->mouse(x, y, button == 1);
}

void App::menuWheel(int dir) {
    if (menuMouseAllowed()) ui_->wheel(dir);
}

void App::updateCursor() {
    const double now = double(SDL_GetTicksNS()) / 1e6;
    const bool show = menuMouseAllowed() && now - mouseMovedMs_ < 3000;
    if (show == cursorShown_) return;
    cursorShown_ = show;
    if (show) SDL_ShowCursor();
    else SDL_HideCursor();
}

// One input action. With the menus: the player's controller layer while
// the song plays, and every action to the menus (GH2's kPad buttons: Start
// pauses through game_screen's script). Without them (--song, the debug
// list): Start pauses, then Start or green / Confirm resumes, Back quits the
// song; in the list Up / Down pick, Left / Right the difficulty, Confirm
// plays, Back quits.
void App::handleAction(const InputEvent& a) {
    if (ui_) {
        // gd01's: Escape (Back) three times in a row on the main menu quits.
        if (a.down) escapes_ = a.action == Action::Back && ui_->currentScreen() == "main_screen" ? escapes_ + 1 : 0;
        if (escapes_ >= 3) {
            running_ = false;
            return;
        }
        if (player_ && begun_ && !paused_) playerAction(a);
        if (a.player >= 0 && a.player < 2) {
            unsigned& f = padFrets_[size_t(a.player)];
            if (isFret(a.action)) f = a.down ? f | (1u << fretOf(a.action)) : f & ~(1u << fretOf(a.action));
            if (a.action == Action::Strum && a.down) ++padStrums_[size_t(a.player)];
        }
        // In a song Back (Esc, a joypad's B) pauses like Start, as in gd01:
        // game_screen pauses on kPad_Start only.
        if (a.action == Action::Back && input_.inGame()) {
            InputEvent start = a;
            start.action = Action::Start;
            ui_->action(start);
            return;
        }
        ui_->action(a);
        return;
    }
    if (player_) {
        if (a.action == Action::Back && a.down && !paused_) {
            endSong();
            return;
        }
        if (a.action == Action::Start && a.down) {
            paused_ = !paused_;
            mixer_.setPaused(paused_);
            if (world_) world_->crowd().audio().setPaused(paused_);
            return;
        }
        if (paused_) {
            if (!a.down) return;
            if (a.action == Action::Back || a.action == Action::Fret1) endSong();
            else if (a.action == Action::Confirm || a.action == Action::Fret0) {
                paused_ = false, mixer_.setPaused(false);
                if (world_) world_->crowd().audio().setPaused(false);
            }
            return;
        }
        playerAction(a);
        return;
    }
    if (!a.down || songs_.empty()) return;
    switch (a.action) {
    case Action::Up: cursor_ = (cursor_ + songs_.size() - 1) % songs_.size(); break;
    case Action::Down: cursor_ = (cursor_ + 1) % songs_.size(); break;
    case Action::Left: difficulty_ = std::max(0, difficulty_ - 1); break;
    case Action::Right: difficulty_ = std::min(kDifficultyCount - 1, difficulty_ + 1); break;
    case Action::Confirm: case Action::Start: case Action::Fret0: message_.clear(), startSong(cursor_); break;
    case Action::Back: running_ = false; break;
    default: break;
    }
}

// The player a pad plays for: with one player every device; with two the
// player whose pad (gamecfg set_player) it is.
Player* App::playerFor(int pad) {
    if (!player2_) return player_.get();
    if (pads_[1] == pad) return player2_.get();
    if (pads_[0] == pad) return player_.get();
    return nullptr;
}

void App::playerAction(const InputEvent& a) {
    if (exploded_ || wonSent_ || lostSent_) return;
    Player* p = playerFor(a.player);
    if (!p || botFor(p)) return;  // autoplay owns that player's frets
    // GH2 stamps a press with the song time of the Beatmatcher's last poll
    // (the watcher reads Beatmatcher +0x90 through 0x8233BBF0, written only
    // by its poll 0x8233A208): the frame's game time, the same for every
    // press in a frame (the joypad poll runs before the game's), so its
    // 52 ms strum repeat and chord-by-fret checks compare frame times
    // (GD02-152) [C; the poll order I].
    const float t = lastT_;
    // On the intro clock the beat-match controllers are off and drop every
    // button (0x822CED30; on again in 0x822E2510 once the clock hands over)
    // [C]: no strum, Star Power or miss before the track is up.
    if (!controllersLive_) {
        const size_t i = p == player2_.get() ? 1 : 0;
        if (isFret(a.action)) {
            const uint32_t bit = 1u << fretOf(a.action);
            heldBeforeLive_[i] = a.down ? heldBeforeLive_[i] | bit : heldBeforeLive_[i] & ~bit;
        }
        return;
    }
    // A paused beatmatch (beatmatch set_paused TRUE, 0x822CECC0 -> 0x822E1F30)
    // turns each player's controller off (its +0x40), on again by set_paused
    // FALSE at the player's next poll (0x822E1E10 / 0x822E2510) [C]: every
    // button in between is dropped. The tutorials pause it around their
    // voice-overs, the tuner and the hopo trainer (those read the pads on their
    // own): a strum there was an overstrum that muted the guitar track until
    // the next hit (#123).
    if (musicPaused_) {
        if (isFret(a.action)) {
            uint32_t& held = heldWhileOff_[p == player2_.get() ? 1 : 0];
            const uint32_t bit = 1u << fretOf(a.action);
            held = a.down ? held | bit : held & ~bit;
        }
        return;
    }
    p->update(t);
    if (isFret(a.action)) {
        if (a.down) p->fretDown(fretOf(a.action), t);
        else p->fretUp(fretOf(a.action), t);
    } else if (a.action == Action::Strum && a.down) {
        p->strum(t);
    } else if (a.action == Action::StarPower) {
        p->starPowerEngage(a.down, t);  // Select / tilt (force_mercury): engaged while held
    } else if (a.action == Action::Whammy && !a.analog) {
        p->setWhammy(a.down);  // a key or button; an analog bar is sampled every frame
    }
}

// beatmatch set_paused: off, the frets the players hold are kept; on again,
// a fret pressed or released meanwhile reaches its player [I: the controller
// re-made at 0x822E1E10 reads the frets as they are].
void App::beatmatchControllers(bool on) {
    for (int k = 0; k < 2; ++k) {
        Player* pl = k == 0 ? player_.get() : player2_.get();
        if (!pl || botFor(pl)) continue;
        uint32_t& held = heldWhileOff_[size_t(k)];
        if (!on) {
            held = pl->heldFrets();
            continue;
        }
        if (!controllersLive_ || exploded_ || wonSent_ || lostSent_) continue;
        const uint32_t was = pl->heldFrets();
        for (int f = 0; f < 5; ++f) {
            const uint32_t bit = 1u << f;
            if ((held & bit) && !(was & bit)) pl->fretDown(f, lastT_);
            else if (!(held & bit) && (was & bit)) pl->fretUp(f, lastT_);
        }
    }
}

// The song clock for this frame: the mixer's, then (after the song is over)
// the wall clock from there: GH2's `game set_realtime TRUE` keeps the track
// moving while the music winds down or stops.
float App::songClock() {
    if (!begun_) return float(-leadInMs_);
    if (overNs_ && !paused_) return overT_ + float(double(SDL_GetTicksNS() - overNs_) / 1e6);
    if (overNs_) return lastT_;
    return float(mixer_.frameTimeMs());
}

// One frame of the song's rules: scripted and autoplay input, the players,
// the track and HUD events, and (with the menus) GH2's game events.
// The intro after beginSong: extend_track at its song time (game.dta runs
// track_panel do_extend_sequence: track_unfurl, the smashers popping with
// nowbar_1..5, then slide_meter_in with meter_slide; without the menus the
// program plays those sounds at the scripts' times), then the controllers at
// -25 ms, the frets held until then synced (fret downs, no strum) [I: the
// sync follows GH1's FUN_0025c070].
void App::updateIntro(float t) {
    if (!begun_) return;
    if (!extendSent_ && t >= extendAtMs_) {
        extendSent_ = true;
        if (ui_) ui_->gameScript("extend_track");
    }
    if (!ui_) {
        // track_panel.dta do_extend_sequence and hud_panel.dta slide_meter_in [C data].
        static const struct {
            float atMs;
            const char* sfx;
        } kIntro[] = {{0, "track_unfurl"}, {1300, "nowbar_1"}, {1400, "nowbar_2"}, {1500, "nowbar_3"},
                      {1600, "nowbar_4"},  {1700, "nowbar_5"}, {2050, "meter_slide"}};
        while (introSfx_ < int(std::size(kIntro)) && t >= extendAtMs_ + kIntro[introSfx_].atMs)
            playSfxArgs(kIntro[introSfx_++].sfx, fxMuted_ ? -96.0f : fxVolumeDb_, 0, 0);
    }
    if (!controllersLive_ && t > kControllersLiveMs) {
        controllersLive_ = true;
        for (int p = 0; p < 2; ++p) {
            Player* pl = p == 0 ? player_.get() : player2_.get();
            if (!pl || botFor(pl)) continue;
            if (musicPaused_) {  // still off: held until beatmatch set_paused FALSE
                heldWhileOff_[size_t(p)] = heldBeforeLive_[size_t(p)];
                continue;
            }
            for (int f = 0; f < 5; ++f)
                if (heldBeforeLive_[size_t(p)] & (1u << f)) pl->fretDown(f, t);
        }
    }
}

// The players' events to their script handlers, which play the game's
// sounds [C]: the PlayerMatcher's miss sink (0x822E2B10: an overstrum or a
// wrong fret, not a passed gem) sends `miss` (player) to beatmatch.dta's
// player_matcher_handlers: miss_gtr, or miss_bass on a bass track; the
// pass sink (0x822E2FD0) looks up miss_whoosh, which no bank on the disc
// has, so a passed gem is silent [C data]. No code sends the handlers'
// `hit` (no "hit" symbol in the executable), so sp_gemhit never plays [C
// by absence]. The Player sends player.dta's handlers phrase_captured
// (sp_awarded 0.2 s later), start_using (sp_deployed, the crowd's
// crowd_upto_good, the track's Star Power bump) and stop_using
// (sp_depleted). Without the menus the program plays the same sounds.
void App::gameSounds(int player, const std::vector<PlayerEvent>& events) {
    const Player* pl = player == 0 ? player_.get() : player2_.get();
    if (!pl) return;
    const bool multi = player2_ != nullptr;
    const float pan = multi ? (player == 0 ? -1.0f : 1.0f) : 0.0f;  // system_script.dta player_pan
    const bool bass = multi && parts_[size_t(player)] == "bass";
    for (size_t k = 0; k < events.size(); ++k) {
        const PlayerEvent& e = events[k];
        if (ui_) {
            gameCallbacks(player, events, k);
            continue;
        }
        const char* matcher = nullptr;
        if (e.kind == PlayerEvent::Kind::Miss) matcher = "miss";
        else if (e.kind != PlayerEvent::Kind::PhraseCaptured && e.kind != PlayerEvent::Kind::StarPowerStart &&
                 e.kind != PlayerEvent::Kind::StarPowerEnd)
            continue;
        if (matcher) playSfxArgs(bass ? "miss_bass" : "miss_gtr", fxMuted_ ? -96.0f : fxVolumeDb_, pan, 0);
        else if (e.kind == PlayerEvent::Kind::PhraseCaptured) pendingAwardMs_ = lastT_ + 200.0f;
        else if (e.kind == PlayerEvent::Kind::StarPowerStart) {
            playSfxArgs(multi ? "sp_deployed_multi" : "sp_deployed", fxMuted_ ? -96.0f : fxVolumeDb_, pan, 0);
            if (track_) track_->animateExtend(2000, 2025, 800, lastT_);
        } else {
            playSfxArgs(multi ? "sp_depleted_multi" : "sp_depleted", fxMuted_ ? -96.0f : fxVolumeDb_, pan, 0);
        }
    }
    if (!ui_ && pendingAwardMs_ > -1e8f && lastT_ >= pendingAwardMs_) {
        pendingAwardMs_ = -1e9f;
        playSfxArgs("sp_awarded", fxVolumeDb_, 0, 0);
    }
}

// One player event to the menus' scripts: the matcher's handlers (miss,
// hopo, swingAtHopo: beatmatch.dta) and the player's (phrase_captured,
// phrase_miss, start_using, stop_using, whammy_start, whammy_end,
// star_gem_hit: player.dta), whose {handle ($this x_callback)} reaches
// the object's sinks; and what the matcher sends the sinks itself [C]:
// gem_hit_callback $slot $hopoable $hopoed (0x822E2748: the gem's lowest
// fret, its HOPO flag, hit as a HOPO), gem_miss_callback $slot_hit $real_slot
// $timing_error (0x822E2B10: the fret played, the gem's lowest fret, how far
// the gem is), gem_pass_callback (0x822E2FD0), held_note_released_callback
// $fraction (the player).
void App::gameCallbacks(int player, const std::vector<PlayerEvent>& events, size_t k) {
    const PlayerEvent& e = events[k];
    const Player* pl = player == 0 ? player_.get() : player2_.get();
    Interp& in = ui_->interp();
    ScriptObject* matcher = in.findObject("player_matcher" + std::to_string(player));
    ScriptObject* perf = in.findObject("player" + std::to_string(player));
    const Value num = Value::integer(player);
    const auto slot = [&](int gem) {
        if (!pl || gem < 0 || gem >= int(pl->chart().gems.size())) return -1;
        const unsigned f = pl->chart().gems[size_t(gem)].frets;
        return f ? std::countr_zero(f) : -1;
    };
    using K = PlayerEvent::Kind;
    switch (e.kind) {
    case K::Miss:
        ui_->callScript(matcher, "miss", {num});
        in.send(matcher, "gem_miss_callback", {Value::integer(e.slot >= 0 ? e.slot : slot(e.gem)), Value::integer(slot(e.gem)), Value::real(e.value)}, false);
        break;
    case K::Hit: {
        bool hopoed = false;
        for (size_t j = k + 1; j < events.size() && !hopoed; ++j) hopoed = events[j].kind == K::Hopo && events[j].gem == e.gem;
        const bool hopoable = pl && e.gem >= 0 && pl->chart().gems[size_t(e.gem)].hopo;
        in.send(matcher, "gem_hit_callback", {Value::integer(slot(e.gem)), Value::integer(hopoable ? 1 : 0), Value::integer(hopoed ? 1 : 0)}, false);
        break;
    }
    case K::Pass: in.send(matcher, "gem_pass_callback", {}, false); break;
    case K::Hopo: ui_->callScript(matcher, "hopo", {}); break;
    case K::SwingAtHopo: ui_->callScript(matcher, "swingAtHopo", {}); break;
    case K::HeldNoteReleased: in.send(perf, "held_note_released_callback", {Value::real(e.value)}, false); break;
    case K::PhraseCaptured: ui_->callScript(perf, "phrase_captured", {num}); break;
    case K::PhraseMissed: ui_->callScript(perf, "phrase_miss", {Value::integer(e.gem)}); break;
    case K::StarPowerStart: ui_->callScript(perf, "start_using", {num}); break;
    case K::StarPowerEnd: ui_->callScript(perf, "stop_using", {num}); break;
    case K::WhammyStart: ui_->callScript(perf, "whammy_start", {}); break;
    case K::WhammyEnd: ui_->callScript(perf, "whammy_end", {}); break;
    case K::StarGemHit: ui_->callScript(perf, "star_gem_hit", {}); break;
    default: break;
    }
}

void App::updateSong(float t) {
    updateIntro(t);
    // The analog whammy bar, sampled every frame (Player's movement detection).
    if (!paused_) {
        if (!player2_) {
            if (!bot_ && input_.analogWhammy()) player_->setWhammyValue(input_.whammyValue(), t);
        } else {
            for (int p = 0; p < 2; ++p) {
                Player& pl = p == 0 ? *player_ : *player2_;
                if (!botFor(&pl) && input_.analogWhammy(pads_[size_t(p)])) pl.setWhammyValue(input_.whammyValue(pads_[size_t(p)]), t);
            }
        }
    }
    const bool over = exploded_ || wonSent_ || lostSent_;
    if (!over && !paused_) {
        keys_.feed(*player_, t);
        if (bot_) bot_->feed(*player_, t);
        if (t >= failAtMs_ && !songLost()) {
            if (coopBand_) coopBand_->forceFail();
            else player_->forceFail();
        }
        player_->update(t);
        if (player2_) {
            if (bot2_) bot2_->feed(*player2_, t);
            player2_->update(t);
        }
        if (coopBand_) coopBand_->poll(t);  // 0x822DEAD0: each co-op player's poll polls the band [C]
    }
    const float dt = std::clamp(float(t - lastFrameMs_), 0.0f, 100.0f);
    lastFrameMs_ = t;
    for (float& f : flashes_) f = std::max(0.0f, f - dt / 150.0f);
    const std::vector<PlayerEvent> events = player_->takeEvents();
    const std::vector<PlayerEvent> events2 = player2_ ? player2_->takeEvents() : std::vector<PlayerEvent>{};
    const std::vector<PlayerEvent> bandEvents = coopBand_ ? coopBand_->takeEvents() : std::vector<PlayerEvent>{};
    // A Star Power phrase counts as started once its first gem is hit or
    // passed: the stats' "<captured>/<started>" (Star Power object +0x5c /
    // +0x60, read at 0x822C7060; counted as Encore's 0x0011e9e0) [C].
    auto phraseStart = [](const Player* pl, const PlayerEvent& e) {
        if (!pl || e.gem < 0 || (e.kind != PlayerEvent::Kind::Hit && e.kind != PlayerEvent::Kind::Pass)) return false;
        const Chart& c = pl->chart();
        const int ph = size_t(e.gem) < c.gems.size() ? c.gems[size_t(e.gem)].phrase : -1;
        return ph >= 0 && size_t(ph) < c.phrases.size() && c.phrases[size_t(ph)].firstGem == e.gem;
    };
    for (const PlayerEvent& e : events) spStarted_[0] += phraseStart(player_.get(), e);
    for (const PlayerEvent& e : events2) spStarted_[1] += phraseStart(player2_.get(), e);
    for (const PlayerEvent& e : events2) {
        if (e.kind == PlayerEvent::Kind::PhraseCaptured) ++spPhrases_[1];
        if (e.kind == PlayerEvent::Kind::EndStreak) ++streaksBroken_[1];
        if (e.kind == PlayerEvent::Kind::StarPowerReady && ui_) ui_->gameEvent("star_power_ready", {Value::integer(1)});
        if (e.kind == PlayerEvent::Kind::BlewBigNote && ui_) ui_->gameEvent("blew_big_note", {Value::integer(1)});
    }
    // Face-off (0x822CFA70) [C]: the game walks the gem list by time and,
    // when the next gem's player_mask differs from the last, sends
    // active_players_changed (mask) to its sinks (the world's camera
    // facing, the characters). Only face-off has masks (0x823450B0).
    if (mode_ == DevMode::FaceOff && !over) {
        const auto& gems = player_->chart().gems;
        while (activeGem_ < gems.size() && t >= gems[activeGem_].ms) ++activeGem_;
        if (activeGem_ < gems.size() && gems[activeGem_].players != activePlayers_) {
            activePlayers_ = gems[activeGem_].players;
            if (ui_) ui_->gameEvent("active_players_changed", {Value::integer(activePlayers_)});
            else if (world_) world_->message("active_players_changed", {Value::integer(activePlayers_)});
        }
    }
    // Co-op: every engage sends sp_engage (player, state) to the game
    // (0x822C80F8; multi_coop's handler plays sp_deploystart.cue).
    if (ui_ && mode_ == DevMode::Coop)
        for (int p = 0; p < 2; ++p)
            for (const PlayerEvent& e : p == 0 ? events : events2)
                if (e.kind == PlayerEvent::Kind::StarPowerEngage)
                    ui_->gameEvent("sp_engage", {Value::integer(p), Value::integer(e.value > 0 ? 1 : 0)});
    for (const PlayerEvent& e : events) {
        if (e.kind == PlayerEvent::Kind::PhraseCaptured) ++spPhrases_[0];
        if (e.kind == PlayerEvent::Kind::EndStreak) ++streaksBroken_[0];
        if (e.kind == PlayerEvent::Kind::StarPowerReady && ui_) ui_->gameEvent("star_power_ready", {Value::integer(0)});
        if (e.kind == PlayerEvent::Kind::BlewBigNote && ui_) ui_->gameEvent("blew_big_note", {Value::integer(0)});
        if (e.kind != PlayerEvent::Kind::Hit || e.gem < 0) continue;
        const Gem& g = player_->chart().gems[size_t(e.gem)];
        for (int f = 0; f < 5; ++f)
            if (g.frets & (1u << f)) flashes_[size_t(f)] = 1.0f;
    }
    const bool gh2 = track_ && hud_ && !debugHighway_;
    if (gh2) {
        track_->onEvents(events, *player_, t);
        hud_->onEvents(events, 0, t);
        if (track2_ && player2_) track2_->onEvents(events2, *player2_, t), hud_->onEvents(events2, 1, t);
        if (coopBand_) hud_->onEvents(bandEvents, -1, t);
    }
    gameSounds(0, events);
    if (player2_) gameSounds(1, events2);
    // The whammy's bend: each player's slip voice, back to speed 1 once it
    // lags 0.9 x max_slip (270 ms); every hit jumps it back in sync.
    for (int k = 0; k < (player2_ && parts_[0] != parts_[1] ? 2 : 1); ++k) {
        const Player* pl = k == 0 ? player_.get() : player2_.get();
        if (pl->guitarHits() != slipHits_[k]) slipHits_[k] = pl->guitarHits(), mixer_.resyncGuitar(k);
        mixer_.setGuitarSlipSpeed(mixer_.guitarSlipMs(k) > 270 ? 1.0f : pl->bendSpeed(), k);
    }
    if (const char* w = SDL_getenv("GD02_WHAMMYLOG")) {  // development aid: a moving bar, logs the deepest lag so far
        static double most = 0;
        player_->setWhammyValue(0.5f + 0.5f * std::sin(t / 150.0f), t);
        if (*w && mixer_.guitarSlipMs(0) > most + 4) most = mixer_.guitarSlipMs(0), SDL_Log("whammy: guitar lag %.0f ms, speed %.3f", most, player_->bendSpeed());
    }
    if (!player2_) {
        mixer_.setGuitarAudible(player_->guitarAudible());
    } else if (parts_[0] != parts_[1]) {
        mixer_.setGuitarAudible(player_->guitarAudible());
        mixer_.setGuitar2Audible(player2_->guitarAudible());
    } else {
        // One part for both: the latest hit or miss of either [I].
        for (const auto* list : {&events, &events2})
            for (const PlayerEvent& e : *list) {
                if (e.kind == PlayerEvent::Kind::Hit || e.kind == PlayerEvent::Kind::Hopo) guitarHeard_ = true;
                if (e.kind == PlayerEvent::Kind::Miss || e.kind == PlayerEvent::Kind::EndStreak) guitarHeard_ = false;
                if (e.kind == PlayerEvent::Kind::HeldNoteReleased && e.value < 1.0f) guitarHeard_ = false;
            }
        mixer_.setGuitarAudible(guitarHeard_);
    }
    // The venue: the song's events, its clock, anims and particles.
    if (world_ && venueView_) {
        worldDriver_.update(*world_, *song_, t, player_.get(), events, player2_.get(), events2, coopBand_.get());
        if (songLost()) worldDriver_.gameLost(*world_);
        else if (t >= song_->endMs) worldDriver_.gameWon(*world_);
        world_->update();
        if (lighting_) lighting_->update();
        if (band_) {
            const gfx::Vec3 c = venueView_->camera().position();
            const std::array<float, 3> cam{c.x, c.y, c.z};
            band_->update(world_->seconds(), world_->beats(), &cam);
        }
        if (director_) {
            director_->setStarPower(player_->starPowerActive() || (player2_ && player2_->starPowerActive()));
            director_->update();
            // Development aid: GD02_FORCE_SHOT=<CamShot> plays that shot whenever another starts.
            if (const char* fs = SDL_getenv("GD02_FORCE_SHOT"))
                if (const auto* shot = venue_->find<scene::CamShot>(fs); shot && director_->shot() != shot) {
                    director_->forceShot(shot);
                    director_->update();
                }
            if (director_->hasCamera()) venueView_->setCamera(director_->camera());
        }
        if (begun_ && t <= float(kTrackExtendMs)) {
            const gfx::Vec3 c = venueView_->camera().position();
            if (!introCamSet_) introCamSet_ = true, introCam0_ = c;
            const double dx = c.x - introCam0_.x, dy = c.y - introCam0_.y, dz = c.z - introCam0_.z;
            introCamTravel_ = std::sqrt(dx * dx + dy * dy + dz * dz);
        }
        // Development aid: GD02_FACE_CAM=<member>[:<distance>[:<degrees>[:<bone>[:<height>]]]] (guitarist0,
        // singer, ...) frames that member's head (or bone) from the director camera's side, turned
        // <degrees> about it (180: from behind), <height> units above it, to check the faces.
        if (const char* fc = SDL_getenv("GD02_FACE_CAM"); fc && *fc && band_) {
            std::vector<std::string> f;
            for (std::string spec = fc;;) {
                const size_t colon = spec.find(':');
                f.push_back(spec.substr(0, colon));
                if (colon == std::string::npos) break;
                spec = spec.substr(colon + 1);
            }
            const std::string& who = f[0];
            const float dist = f.size() > 1 ? std::strtof(f[1].c_str(), nullptr) : 22.0f;
            const float turn = f.size() > 2 ? std::strtof(f[2].c_str(), nullptr) * 3.14159265f / 180 : 0.0f;
            const float up = f.size() > 4 ? std::strtof(f[4].c_str(), nullptr) : 0.0f;
            scene::Xfm head;
            const bool found = f.size() > 3 && !f[3].empty() ? band_->objectXfm(who, f[3], head)
                                                             : band_->objectXfm(who, "bone_head.mesh", head) || band_->objectXfm(who, "bone_head.trans", head);
            if (found) {
                const gfx::Vec3 target{head.pos[0], head.pos[1], head.pos[2]};
                // From the side the director camera is on, level with the head.
                gfx::Vec3 dir = venueView_->camera().position() - target;
                dir.z = 0;
                if (gfx::dot(dir, dir) < 1e-6f) dir = {0, -1, 0};
                dir = gfx::normalize(dir);
                dir = {dir.x * std::cos(turn) - dir.y * std::sin(turn), dir.x * std::sin(turn) + dir.y * std::cos(turn), 0};
                const gfx::Vec3 eye = target + dir * dist + gfx::Vec3{0, 0, up};
                gfx::Camera cam = gfx::Camera::lookAt(eye, target);
                cam.yFov = 0.6f;
                venueView_->setCamera(cam);
            }
        }
        venueView_->update();
    }
    if (!ui_) return;
    // The beatmatcher's beat and downbeat to the game (0x00121e78, $beat
    // the beat's number) [C]: game.dta's claps under Star Power, the
    // players' on_downbeat; the world has its own (game/world_driver.h).
    if (!paused_)
        for (; gameBeat_ < song_->beats.size() && song_->beats[gameBeat_].ms <= t; ++gameBeat_) {
            ui_->interp().var("beat") = Value::integer(int(gameBeat_));
            ui_->gameScript("beat");
            if (song_->beats[gameBeat_].measure) ui_->gameScript("downbeat");
        }
    // The game's parsers at the song's beat (events_parser, click_parser).
    if (!paused_ && t >= 0) {
        const double beat = song_->tempo.msToTick(t) / std::max(1, song_->tempo.division());
        if (gameParsers_) gameParsers_->poll(beat);
        if (eventsParser_) eventsParser_->poll(ui_->interp(), beat);
    }
    // Practice has no game over (game_over_sequence FALSE): practice_end at
    // the end section's end (the task 0x00106840 schedules) [C].
    if (mode_ == DevMode::Practice) {
        if (!practiceEndSent_ && t >= practiceEndMs_) {
            practiceEndSent_ = true;
            ui_->gameEvent("practice_end");
        }
        return;
    }
    // GH2's game events: the song won at its end (game_won_msg: the track
    // explodes, the music stops), or lost (game_lost: the music winds down);
    // then game_outro_complete takes the menus on.
    const uint64_t now = SDL_GetTicksNS();
    if (!wonSent_ && !lostSent_ && !songLost() && t >= song_->endMs) {
        wonSent_ = true, overNs_ = now, overT_ = t, outroAtNs_ = now + uint64_t(kExplodeOutroMs * 1e6);
        // GH2's order: the result, then game_over (0x822CB5B8).
        if (band_) band_->setResult(true);
        // $encore: the crowd calls for an encore (0x822CA6E0), every player's crowd full.
        if (encoreCheck_)
            for (int p = 0; p < 2; ++p)
                if (Player* pl = p == 0 ? player_.get() : player2_.get()) pl->setCrowdRating(1.0f);
        ui_->gameEvent("game_won_msg", {Value::integer(encoreCheck_ ? 1 : 0)});
        ui_->gameEvent("game_over");
    }
    if (!wonSent_ && !lostSent_ && songLost()) {
        lostSent_ = true, overNs_ = now, overT_ = t, outroAtNs_ = now + uint64_t(kLoseOutroMs * 1e6);
        if (band_) band_->setResult(false);
        ui_->gameEvent("game_lost");
        if (encoreCheck_) ui_->gameEvent("encore_lost");
        ui_->gameEvent("game_over");
    }
    if ((wonSent_ || lostSent_) && !outroSent_ && !paused_ && now >= outroAtNs_) {
        outroSent_ = true;
        ui_->gameEvent("game_outro_complete");
    }
}

void App::frameSong() {
    float t = float(mixer_.frameTimeMs());
    actions_.clear();
    input_.poll(SDL_GetTicksNS(), actions_);  // touch chords
    for (const InputEvent& a : actions_) handleAction(a);
    if (!player_) return;
    // A failed song: the music winds down over 2 s and stops (game.dta
    // slow_music); the screen runs on the wall clock from then on.
    if (failTicks_) {
        const float since = float(double(SDL_GetTicksNS() - failTicks_) / 1e6);
        mixer_.setSpeed(std::max(0.0f, (kLoseSlowMs - since) / kLoseSlowMs));
        if (since >= kLoseSlowMs) mixer_.setPaused(true);
        t = failMs_ + since;
    }
    updateSong(t);
    lastT_ = t;
    // The song is won at its end: the track explodes (game.dta game_won_msg:
    // {track_panel explode}, beatmatch paused).
    const bool gh2 = track_ && hud_ && !debugHighway_;
    if (!songLost() && !exploded_ && t >= song_->endMs && mode_ != DevMode::Practice) {
        exploded_ = true;
        if (track_) track_->explode(t);
        if (track2_) track2_->explode(t);
        if (hud_) hud_->won(t);
    }
    drawSong(t);
    // A failed song closes a little after the fail (GH2's lose screen comes later).
    if (songLost() && failMs_ < -1e8f) failMs_ = t, failTicks_ = SDL_GetTicksNS();
    const float outro = exploded_ && gh2 ? kExplodeOutroMs : kOutroMs;
    if (!paused_ && mode_ != DevMode::Practice && (t > song_->endMs + outro || (songLost() && t > failMs_ + 3000))) endSong();
}

// One frame with GH2's menus: the scripted keys, the UI's update (which
// may start or end the song), the song's rules, then the UI's drawing (the
// track and HUD are its game panels).
void App::frameUi() {
    const double now = double(SDL_GetTicksNS()) / 1e6 - uiStartMs_;
    updateCursor();
    actions_.clear();
    input_.poll(SDL_GetTicksNS(), actions_);
    for (const InputEvent& a : actions_) handleAction(a);
    for (const MenuKeys::Key& k : menuKeys_.due(now)) {
        if (k.keycode) {  // a real key, through the input layer (next frame's events)
            for (int edge : {1, -1}) {
                if ((edge > 0 && k.edge < 0) || (edge < 0 && k.edge > 0)) continue;
                SDL_Event e{};
                e.type = edge > 0 ? SDL_EVENT_KEY_DOWN : SDL_EVENT_KEY_UP;
                e.key.timestamp = SDL_GetTicksNS();
                e.key.key = SDL_Keycode(k.keycode);
                e.key.scancode = SDL_GetScancodeFromKey(e.key.key, nullptr);
                e.key.down = edge > 0;
                SDL_PushEvent(&e);
            }
        } else if (k.mouse) {  // the mouse, as its events would (menu units)
            if (k.mouse >= 4) menuWheel(k.mouse == 4 ? -1 : 1);
            else menuMouse(k.mx, k.my, k.mouse == 2 ? 1 : k.mouse == 3 ? 3 : 0);
        } else if (k.padAxis >= 0) {
            if (SDL_Joystick* j = virtualPad_ ? SDL_GetJoystickFromID(virtualPad_) : nullptr)
                SDL_SetJoystickVirtualAxis(j, k.padAxis, Sint16(std::clamp(k.axisValue, -32768, 32767)));
            else
                SDL_Log("GD02_KEYS: a \"j\" item needs GD02_VIRTUAL_PAD");
        } else if (k.padButton >= 0) {
            if (SDL_Joystick* j = virtualPad_ ? SDL_GetJoystickFromID(virtualPad_) : nullptr)
                SDL_SetJoystickVirtualButton(j, k.padButton, k.edge > 0);
            else
                SDL_Log("GD02_KEYS: a \"j\" item needs GD02_VIRTUAL_PAD");
        } else {
            if (k.edge >= 0) ui_->buttonDown(k.button, k.player);
            if (k.edge <= 0) ui_->buttonUp(k.button, k.player);
        }
    }
    if (walk_) {
        walk_->poll(*ui_, now);
        if (walk_->done()) running_ = false;
    }
    // Enhanced Options opened after a song (the backdrop went with the song's
    // venue): the screen has drawn once without it; it loads now and fades in.
    if (backdropDue_) {
        backdropDue_ = false;
        if (backdropShown_) loadBackdrop();
    }
    ui_->update();
    pollPreview();
    if (!running_) return;
    // The menus get the guitar's green / red as Confirm / Back when no song is being played.
    // (Each mode's game_screen: modes.dta's quick play / career, practice, the tutorials.)
    const std::string screen = ui_->currentScreen();
    input_.setInGame(player_ && begun_ && !paused_ && (screen == "game_screen" || screen == "practice_game_screen" || screen == "tut_script_screen"));
    if (player_ && begun_) {
        const float t = songClock();
        updateSong(t);
        lastT_ = t;
    } else if (backdrop_) {
        updateBackdrop();
    }
    canvas_.begin({0, 0, 0, 255});
    if (backdropWarm_) {
        // The preloaded backdrop's first draw (~70 ms: uploads, programs)
        // here, under black, not on the frame Enhanced Options opens.
        backdropWarm_ = false;
        if (backdrop_ && worldDraw_) {
            const uint64_t t0 = SDL_GetTicksNS();
            drawWorld();
            canvas_.fillRect(0, 0, 1e5f, 1e5f, {0, 0, 0, 255});
            if (const char* l = SDL_getenv("GD02_UILOG"); l && *l && *l != '0')
                SDL_Log("ui: menu backdrop warmed in %.1f ms", double(SDL_GetTicksNS() - t0) / 1e6);
        }
    }
    ui_->draw();
    drawTouchButtons();
    drawFpsCounter();
    drawBackendLabel();
    shootScreens();
    // GD02_SCREENSHOT_AT: wall-clock ms in the menus, "s<ms>" song times.
    if (captureMenuScreenshot(canvas_, now, player_ && begun_ ? double(lastT_) : -1e9)) running_ = false;
    canvas_.end();
}

// Development aid: GD02_SHOTS=<dir> (or the walk test's GD02_WALK_SHOTS)
// saves each screen the menus reach, once settled, as <dir>/NN_<screen>.bmp.
void App::shootScreens() {
    const char* dir = SDL_getenv("GD02_WALK_SHOTS");
    if (!dir) dir = SDL_getenv("GD02_SHOTS");
    if (!dir || !ui_) return;
    const auto& h = ui_->history();
    const double now = double(SDL_GetTicksNS()) / 1e6;
    if (h.size() > shotsTaken_ && !ui_->inTransition()) {
        if (shotDue_ < 0 || shotScreen_ != h.back()) shotDue_ = now + 700, shotScreen_ = h.back();
        if (now >= shotDue_ && ui_->currentScreen() == shotScreen_) {
            char name[32];
            std::snprintf(name, sizeof name, "%02zu_", h.size());
            const std::string path = std::string(dir) + "/" + name + shotScreen_ + ".bmp";
            if (::saveScreenshot(canvas_, path)) SDL_Log("screen shot: %s", path.c_str());
            shotsTaken_ = h.size();
            shotDue_ = -1;
        }
    }
}

// ---- UiHost

bool App::gameLoad(const GameSetup& setup, std::string& error) {
    auto it = std::find_if(songs_.begin(), songs_.end(), [&](const SongInfo& s) { return s.id == setup.song; });
    if (it == songs_.end()) {
        error = "no song '" + setup.song + "'";
        return false;
    }
    syncOffsetMs_ = setup.syncOffsetMs;
    gh2Mode_ = setup.mode;
    songBlock_ = setup.songBlock, skipIntro_ = setup.skipIntro;
    crowdRatingActive_ = setup.crowdRatingActive;
    practiceSpeed_ = std::clamp(setup.practiceSpeed, 0.1f, 1.0f);
    practiceStartTick_ = setup.practiceStartTick, practiceEndTick_ = setup.practiceEndTick;
    bandOutfit_ = setup.outfit, bandGuitar_ = setup.guitar, bandSkin_ = setup.skin;
    encoreCheck_ = setup.encoreCheck, encoreFx_ = setup.encoreFx, campaignFinal_ = setup.campaignFinal;
    // Enhanced Options > Autoplay (as --autoplay).
    const bool autoplay = setup.autoplay || options_.autoplay || envOn("GD02_AUTOPLAY") || (walk_ && walk_->autoplay()) || enhancedValue("autoplay") == "on";
    // The mode and the players (docs/multiplayer.md).
    mode_ = setup.numPlayers > 1 ? modeOf(setup.mode) : setup.mode == "practice" ? DevMode::Practice : DevMode::Single;
    if (twoPlayers(mode_) != (setup.numPlayers > 1)) mode_ = DevMode::Single;
    difficulties_ = {std::clamp(setup.difficulty, 0, kDifficultyCount - 1), std::clamp(setup.difficulties[1], 0, kDifficultyCount - 1)};
    parts_ = setup.parts;
    pads_ = setup.pads;
    input_.setLefty(setup.leftys[0] || setup.lefty, setup.leftys[1]);
    if (!loadSong(*it, setup.difficulty, autoplay, setup.bandVolume, setup.guitarVolume, setup.fastIntro)) {
        error = message_;
        return false;
    }
    if (track_) track_->setLefty(setup.lefty || setup.leftys[0]);
    if (track2_) track2_->setLefty(setup.leftys[1]);
    overNs_ = 0;
    return true;
}

void App::gameBegin() {
    for (int s = 0; s < 2; ++s) hadDevice_[s] = input_.padConnected(s);
    overNs_ = 0;
    // GamePanel's start (0x822CCA60): an encore begins with every crowd full.
    if (encoreFx_)
        for (int p = 0; p < 2; ++p)
            if (Player* pl = p == 0 ? player_.get() : player2_.get()) pl->setCrowdRating(1.0f);
    beginSong();
}

int App::gameCounter(int player, const std::string& key) const {
    if (key == "surface_overrides") return track_ ? track_->surfaceOverrides() : 0;
    if (key == "mixer_band_pct") return int(std::lround(bandVolume_ * 100));
    if (key == "mixer_guitar_pct") return int(std::lround(guitarVolume_ * 100));
    if (key == "band_fx_particles") return venueView_ ? venueView_->bandView().fxParticles() : 0;
    if (key.rfind("venue_loaded:", 0) == 0) {  // the walks: is that venue's world the one loaded
        for (VenueVariant var : {VenueVariant::Single, VenueVariant::Mp, VenueVariant::Coop})
            if (venue_ && venuePath_ == venues::worldMilo(key.substr(13), var)) return 1;
        return 0;
    }
    if (key == "spot_shadows") return venueView_ ? venueView_->spotlights().shadowsTotal() : 0;
    // GD02-162: the longest frame's work (ms) since the last "frame_mark".
    if (key == "frame_mark") return frameMaxNs_ = 0, 0;
    if (key == "frame_max_ms") return int(frameMaxNs_ / 1'000'000ull);
    // W12F-11: the foreign previews asked for (worker), and a preview playing.
    if (key == "preview_asks") return previewAsks_;
    if (key == "preview_playing") return music_ == Music::Preview ? 1 : 0;
    // GD02-164: the song over (won or lost), and the HUD's displays hidden.
    if (key == "song_over") return wonSent_ || lostSent_ ? 1 : 0;
    if (key == "hud_displays_hidden") return hud_ ? int(hud_->displaysHidden()) : -1;
    // issue #125: the rock-meter drop shadow (meter_extras.grp) drawn last frame;
    // on_game_over must clear it with the meters (so 0 after "You Rock").
    if (key == "hud_shadow_shown") return hud_ ? int(hud_->shadowShown()) : -1;
    const int p = std::clamp(player, 0, 1);
    if (key == "sp_phrases") return spPhrases_[p];
    if (key == "sp_started") return spStarted_[p];
    if (key == "streaks_broken") return streaksBroken_[p];
    if (key == "gems") {
        const Player* pl = gamePlayer(p);
        return pl ? int(pl->chart().gems.size()) : 0;
    }
    // The track's Star Power phrase effects (--walktest star_phrase).
    if (const TrackView* tv = p == 1 ? track2_.get() : track_.get()) {
        if (key == "star_smashes") return tv->starSmashes();
        if (key == "star_glow_lines") return tv->starGlowLines();
        if (key == "star_combos") return tv->comboStarts();
        if (key == "held_tail_width") return int(std::lround(tv->heldTailWidest() * 1000));
        if (key == "held_glow_scale") return int(std::lround(tv->heldGlowScale() * 1000));
        if (key == "tail_now_ms") return int(tv->tailNowMs());
    }
    return 0;
}

void App::trackCommand(const std::string& msg, const std::vector<Value>& args) {
    // A player's extend anim (player.dta start_using's Star Power bump) or
    // the panel's (game.dta beat with the barf cheat): animate (range a b)
    // (period s) [(units u)]; the panel's own range 0..1920 is the extend
    // sequence the track view times itself (render/track_view.h).
    if (msg == "player_animate" || msg == "animate") {
        float from = -1, to = -1, period = 0;
        for (size_t k = msg == "animate" ? 0 : 1; k < args.size(); ++k) {
            const Value& v = args[k];
            if (v.type != Value::Type::Array || !v.array || v.array->empty()) continue;
            const std::vector<Value>& l = *v.array;
            const std::string key = l[0].str();
            if (key == "range" && l.size() >= 3) from = l[1].number(), to = l[2].number();
            if (key == "period" && l.size() >= 2) period = l[1].number();
        }
        if (from < 1920 || to < from) return;
        const int p = msg == "animate" ? -1 : args.empty() ? 0 : args[0].integerValue();
        if (track_ && p != 1) track_->animateExtend(from, to, period * 1000.0f, lastT_);
        if (track2_ && p != 0) track2_->animateExtend(from, to, period * 1000.0f, lastT_);
        return;
    }
    // The track view keeps its own intro, extend and smasher animations
    // (render/track_view.h); explode is the scripts' (game_won_msg).
    if (msg == "explode" && !exploded_) {
        exploded_ = true;
        if (track_) track_->explode(lastT_);
        if (track2_) track2_->explode(lastT_);
    }
}

void App::hudCommand(const std::string& msg, const std::vector<Value>& args) {
    // set_win_showing TRUE: the HUD's win message (HudView::won); the meters
    // and SONG FAILED are the HUD view's own.
    if (msg == "set_win_showing" && !args.empty() && args[0].truthy() && hud_) hud_->won(lastT_);
    // on_game_over (game_won_msg, game_lost): the displays go (GD02-164).
    if (msg == "on_game_over" && hud_) hud_->gameOver();
}

// The world: drawn into GH2's HDR buffer and post-processed (bloom, DOF,
// luminance map; render/post_fx.h), or straight to the screen with
// GD02_POST=0; the track and HUD then go on top, as GH2's final pass leaves
// them out. No venue yet: nothing is drawn and the frame is as before.
void App::drawWorld() {
    if (!worldDraw_) return;
    canvas_.flush();
    gfx::Renderer& r = canvas_.renderer();
    const float clear[4] = {0, 0, 0, 1};
    if (r.post().begin(clear)) {
        worldDraw_(r, true);
        r.post().end();
    } else {
        worldDraw_(r, false);
    }
}

// The venue: its milos (game/venue.h), the world runtime on the UI's
// interpreter (or its own without the menus) and its view, drawn by
// drawWorld from the static first shot (INTRO) and the INTRO lighting preset
// until the director (M8 phase 2).
bool App::loadVenue(const std::string& venue, VenueVariant variant) {
    const std::string path = venues::worldMilo(venue, variant);
    if (venue_ && path == venuePath_) return true;
    unloadVenue();
    const uint64_t start = SDL_GetTicksNS();
    try {
        venue_ = std::make_unique<Venue>(*data_, venue, variant, ui_ ? ui_->interp().language : std::string("eng"));
        for (const auto& p : venue_->problems()) SDL_Log("venue: %s", p.c_str());
        const DataNode* objects = ui_ && ui_->bootTree() ? ui_->bootTree()->find("objects") : nullptr;
        world_ = std::make_unique<World>(*venue_, ui_ ? &ui_->interp() : nullptr, objects);
        world_->onSound = [this](const std::string& name) { recordSfx(name); };
        if (synth_) {
            world_->setSynth(synth_.get());
            // The venue bank's samples decode now, not at their first cue.
            for (const auto& p : venue_->parts()) synth_->preload(p.milo->root());
        }
        venueCache_ = std::make_unique<gfx::SceneCache>(canvas_.renderer().device());
        venueView_ = std::make_unique<VenueView>(*world_, *venueCache_);
        lighting_ = std::make_unique<LightPresets>(*world_);
        director_ = std::make_unique<CameraDirector>(*world_);
        // The crowd: each shot's crowd3d / rotate (game/crowd.h), and its audio.
        director_->onShotStarted = [this](const scene::CamShot& s) { world_->crowd().startShot(&s); };
        world_->crowd().audio().open();
        if (!ui_)
            director_->provideGameObjects(variant != VenueVariant::Single,
                                          mode_ == DevMode::FaceOff      ? "multi_vs"
                                          : mode_ == DevMode::ProFaceOff ? "multi_fo"
                                          : mode_ == DevMode::Coop       ? "multi_coop"
                                                                         : "single",
                                          parts_);
    } catch (const std::exception& e) {
        SDL_Log("venue %s: %s", path.c_str(), e.what());
        unloadVenue();
        return false;
    }
    venuePath_ = path;
    applyEnhancedLook();  // the director's shake, the venue extras
    if (const scene::LightPreset* p = world_->firstPreset()) world_->applyPreset(*p, 0);
    if (song_ && info_) startBand(*info_, *song_);
    // The static shot's PostProc (its `postprocess` flag) [I: the director
    // selects it on every shot from phase 2 on].
    venuePostOn_ = false;
    if (const scene::CamShot* shot = venueView_->shot())
        if (auto* pp = venue_->find<scene::PostProc>(shot->flag("postprocess"))) {
            const gfx::TextureId lum = pp->luminanceMap.empty() ? gfx::TextureId{} : venueCache_->texture(pp, pp->luminanceMap);
            venuePost_ = gfx::postProcState(*pp, lum);
            venuePostOn_ = true;
        }
    worldDraw_ = [this](gfx::Renderer& r, bool hdr) {
        if (!venueView_) return;
        int x = 0, y = 0, w = 0, h = 0;
        r.pictureRect(x, y, w, h);
        if (hdr) {
            // The current shot's PostProc and depth of field (the director's;
            // before the first shot, the static one's).
            if (director_ && director_->shot()) {
                const scene::PostProc* pp = director_->postProc();
                if (pp) r.post().select(gfx::postProcState(*pp, pp->luminanceMap.empty() ? gfx::TextureId{} : venueCache_->texture(pp, pp->luminanceMap)));
                else r.post().reset();
                const CameraDirector::Dof& d = director_->dof();
                const gfx::Camera& c = director_->camera();
                if (d.on && d.maxBlur > 0) r.post().setDof(gfx::DofState::fromShot(d.focus, d.blurDepth, d.maxBlur, c.nearPlane, c.farPlane));
                else r.post().clearDof();
            } else if (venuePostOn_) {
                r.post().select(venuePost_);
            }
            r.post().size(w, h);
        }
        // The band's feet and the clock for the Enhanced Options' venue extras.
        if (enhancedLook_.any()) {
            std::vector<gfx::Vec3> feet;
            if (band_)
                for (const auto& m : band_->members())
                    if (scene::Xfm x; band_->objectXfm(m->slot, "", x)) feet.push_back({x.pos[0], x.pos[1], x.pos[2]});
            venueView_->setBandFeet(std::move(feet));
            // Frozen with the backdrop (its dust stays where it is).
            if (!backdrop_ || !backdrop_->frozen) venueView_->setTimeSec(float(double(SDL_GetTicksNS()) / 1e9));
        }
        venueView_->draw(r, w, h, hdr);
        if (hdr) enhancedFrame(r);
    };
    SDL_Log("venue %s %s loaded in %.0f ms: %d milos, %d proxies, shot %s", venue.c_str(), venues::variantName(variant),
            double(SDL_GetTicksNS() - start) / 1e6, int(venue_->parts().size()), int(venue_->proxies().size()),
            venueView_->shot() ? venueView_->shot()->name.c_str() : "none");
    return true;
}

void App::unloadVenue() {
    backdrop_.reset();  // it lives in the venue's world
    band_.reset();
    worldDraw_ = nullptr;
    director_.reset();
    lighting_.reset();
    venueView_.reset();
    world_.reset();
    venue_.reset();
    venueCache_.reset();
    venuePath_.clear();
}

// GH2's play_sfx / synth play_sequence: the game's banks, then the venue's
// (crowd_win, encore_yes... from the UI's scripts).
void App::recordSfx(const std::string& name) {
    if (begun_ && player_ && songSfx_.size() < 256) songSfx_.emplace_back(name, double(lastT_));
    if (sfxHistory_.size() >= 1024) sfxHistory_.erase(sfxHistory_.begin(), sfxHistory_.begin() + 512);
    sfxHistory_.push_back(name);
}

bool App::playSfxArgs(const std::string& name, float volumeDb, float pan, float transpose) {
    // Development aid: GD02_SFXLOG=1 logs every sound the scripts or the game play.
    static const bool sfxLog = envOn("GD02_SFXLOG");
    if (sfxLog) SDL_Log("sfx: %s (%.1f dB, pan %.2f)%s", name.c_str(), double(volumeDb), double(pan), begun_ && player_ ? (" at song " + std::to_string(int(lastT_)) + " ms").c_str() : "");
    // The game's banks, then the venue's (whose playSound records it itself).
    if (synth_ && synth_->play(name, volumeDb, pan, transpose)) return recordSfx(name), true;
    if (synth_ && world_ && world_->venue().find(name)) return world_->playSound(name, nullptr, volumeDb, pan, transpose);
    recordSfx(name);
    return false;
}

void App::stopSfx(const std::string& name) {
    if (!synth_) return;
    if (!synth_->stop(name) && world_) world_->stopSound(name);
}

// The band (game/band.h) once the song begins in a venue: the players'
// outfits, guitars and skins from their configs (the menus: quick play's
// song character, the career's chosen one, ui/char_select.h; without the
// menus the song's quickplay one). GD02_CHAR=<outfit>, GD02_GUITAR=<guitar>
// and GD02_SKIN=<skin> override player 0's; GD02_NO_BAND=1 leaves the
// stage empty.
void App::startBand(const SongInfo& info, const Song& song, bool backdrop) {
    band_.reset();
    if (!world_ || envOn("GD02_NO_BAND")) return;
    Band::Config cfg;
    cfg.players = backdrop ? 1 : twoPlayers(mode_) ? 2 : 1;
    // Co-op: a player on the bass plays the bass track (bass_strum) [C data: char_objects.dta].
    if (!backdrop && mode_ == DevMode::Coop)
        for (int p = 0; p < 2; ++p) cfg.bass[size_t(p)] = parts_[size_t(p)] == "bass";
    if (!backdrop) {
        cfg.character = bandOutfit_, cfg.guitar = bandGuitar_, cfg.skin = bandSkin_;
        cfg.encore = encoreCheck_, cfg.campaignFinal = campaignFinal_;
        if (const char* c = SDL_getenv("GD02_CHAR")) cfg.character[0] = c;
        if (const char* g = SDL_getenv("GD02_GUITAR")) cfg.guitar[0] = g, cfg.skin[0].clear();
        if (const char* k = SDL_getenv("GD02_SKIN")) cfg.skin[0] = k;
    }
    // The Air Guitar cheat: a symbol in $cheat_guitar is every guitarist's
    // guitar (change_guitar 0x822B6250) [C]; long_cheats.dta sets air_guitar.
    if (ui_)
        if (const Value g = ui_->interp().var("cheat_guitar"); g.type == Value::Type::Symbol && !g.s.empty())
            for (int p = 0; p < cfg.players; ++p) cfg.guitar[size_t(p)] = g.s, cfg.skin[size_t(p)].clear();
    const DataNode* objects = ui_ && ui_->bootTree() ? ui_->bootTree()->find("objects") : nullptr;
    try {
        band_ = std::make_unique<Band>(*world_, *data_, info, cfg, objects);
        if (backdrop) {
            band_->rating = [](int) { return 0.8f; };
            band_->excitement = [] { return 3; };  // kExcitementGreat: the crowd and the band at their liveliest
        } else {
            band_->rating = [this](int p) {
                const Player* pl = p == 0 ? player_.get() : player2_.get();
                return pl ? pl->rockMeter() : 0.5f;
            };
            band_->excitement = [this] { return worldDriver_.excitementLevel(); };
            if (mode_ == DevMode::FaceOff || mode_ == DevMode::ProFaceOff) {
                band_->lead = [this](int p) {
                    const Player* me = p == 0 ? player_.get() : player2_.get();
                    const Player* other = p == 0 ? player2_.get() : player_.get();
                    return me && other ? other->score() - me->score() : 0;
                };
                // 0x822C6DC0, 0x822BB358 [C]: the higher average multiplier x the normalised base score / 30.
                band_->leadLimit = [this] {
                    if (!player_ || !player2_) return 1e30f;
                    return std::max(player_->averageMultiplier(), player2_->averageMultiplier()) * float(player_->baseScore()) * player_->normalisation() * (1.0f / 30.0f);
                };
            }
        }
        // The band's performance MIDI: a foreign song's lives on its own disc
        // (data_ can't read it), so take its bytes from the shared reader. The
        // GH1 and GH2 chart MIDIs share the band/venue track layout, so the
        // on-stage band animates for a foreign song as for a native one.
        std::vector<uint8_t> perfMidi = info.foreign() ? loadForeignMidi(foreignLib_, info) : data_->read(info.audio.midiPath);
        // A GH3 foreign song ships no performance MIDI (its band/venue data is
        // compiled QB, not a MIDI, so the reader returns no bytes). Borrow a
        // native GH2 song's performance MIDI so the band is still ON STAGE and
        // animating generically — exact fretting to the foreign chart stays the
        // known deferred limitation, but an absent band is a bug. Round-robin a
        // native song for variety.
        if (info.foreign() && perfMidi.empty()) {
            std::vector<const SongInfo*> natives;
            for (const SongInfo& s : songs_)
                if (!s.foreign() && !s.audio.midiPath.empty()) natives.push_back(&s);
            if (!natives.empty()) {
                const SongInfo* nat = natives[size_t(std::max(0, info.foreignSong)) % natives.size()];
                try {
                    perfMidi = data_->read(nat->audio.midiPath);
                } catch (const std::exception& e) {
                    SDL_Log("band fallback midi: %s", e.what());
                }
            }
        }
        // parseMidi throws on empty/invalid bytes; a thrown exception here used
        // to reset the band (no band on stage). Keep the band present even with
        // no usable MIDI by handing loadSong an empty tempo-only MidiFile.
        MidiFile perf;
        if (!perfMidi.empty()) {
            try {
                perf = parseMidi(perfMidi);
            } catch (const std::exception& e) {
                SDL_Log("band midi: %s", e.what());
            }
        }
        band_->loadSong(perf, &song);
        // The characters enter with the world (World::start); a world already
        // started (the menus' world_panel) gets them at once.
        if (world_->started()) band_->enter();
        for (const auto& p : band_->problems()) SDL_Log("band: %s", p.c_str());
    } catch (const std::exception& e) {
        SDL_Log("band: %s", e.what());
        band_.reset();
    }
}

// world_panel's milo: ../world/<v>/<v>[_mp|_coop].milo (GD02_VENUE replaces the venue).
void App::worldLoad(const std::string& path) {
    if (backdrop_) unloadVenue();  // a song: a fresh world, even in the backdrop's venue
    for (const std::string& v : venues::names())
        for (VenueVariant var : {VenueVariant::Single, VenueVariant::Mp, VenueVariant::Coop})
            if (venues::worldMilo(v, var) == path) {
                const std::string over = venues::fromEnv();
                loadVenue(over.empty() ? v : over, var);
                return;
            }
    SDL_Log("world_panel: %s is not a venue", path.c_str());
}

void App::worldEnter() {
    // WORLD_OBJECT_BASE enter and the `start` triggers; the panel's script
    // sends single_player / multi_player itself.
    if (world_) world_->start(false, false);
}

void App::drawTrack() {
    if (!player_ || !song_) return;
    canvas_.flush();
    canvas_.renderer().device().clear(nullptr, true);
    float speed = trackSpeed();
    // The Hyper Speed cheat: track_speed x 1.5 (0x826967B8) [C].
    if (ui_ && ui_->cheatOn("cheat_hyper_speed_mode")) speed *= 1.5f;
    if (track_ && !debugHighway_) {
        // Audio / Video Calibration: the highway follows the heard delay and
        // is drawn ahead by the video delay (trackDrawMs).
        const float drawT = trackDrawMs(lastT_);
        track_->draw(canvas_.renderer(), *sceneCache_, *song_, *player_, drawT, speed);
        if (track2_ && player2_) track2_->draw(canvas_.renderer(), *sceneCache_, *song_, *player2_, drawT, speed);
        updateTouchLanes();
    } else {
        highway_.draw(canvas_, *song_, *player_, lastT_, speed, info_ ? info_->name : "", flashes_);
    }
}

void App::drawHud() {
    if (!player_ || !hud_ || debugHighway_) return;
    canvas_.flush();
    canvas_.renderer().device().clear(nullptr, true);
    std::vector<PerformerState> players{player_->state()};
    if (player2_) players.push_back(player2_->state());
    const PerformerState band = coopBand_ ? coopBand_->state() : PerformerState{};
    hud_->draw(canvas_.renderer(), *sceneCache_, canvas_, players, coopBand_ ? &band : nullptr, lastT_);
}

void App::stopMusic() {
    if (music_ != Music::None && !player_) mixer_.stop();
    music_ = Music::None;
}

void App::songPreview(const std::string& songId) {
    if (player_) return;
    previewWant_.clear();
    previewLoader_.drop();
    if (songId.empty()) {
        if (music_ == Music::Preview) stopMusic();
        return;
    }
    auto it = std::find_if(songs_.begin(), songs_.end(), [&](const SongInfo& s) { return s.id == songId; });
    if (it == songs_.end()) return;
    // The preview: the song's (preview a b) window looped. A foreign song's
    // audio is on its own disc; take it from the shared reader so its preview
    // loops in the Custom Songs overlay like a native.
    auto open = [](std::unique_ptr<AudioSource> s, const SongInfo& info) -> std::unique_ptr<AudioSource> {
        if (!s) return nullptr;
        double pStart = info.previewStartMs, pEnd = info.previewEndMs;
        // A foreign song whose reader exposes no preview window (GH3 keeps its
        // preview offsets in compiled QB, which gd/core/gh3 does not read, so
        // both are 0) would otherwise preview from frame 0 — the quiet intro,
        // which reads as "no preview". Pick a slice a third of the way in, like
        // a stored window, clamped to the song's length (the whole song for a
        // very short one).
        if (info.foreign() && pStart <= 0 && pEnd <= 0) {
            const uint64_t len = s->lengthFrames();
            const double sr = s->sampleRate() > 0 ? double(s->sampleRate()) : 44100.0;
            if (len > 0) {
                const double totalMs = double(len) * 1000.0 / sr;
                pStart = std::min(30000.0, totalMs * 0.33);
                pEnd = std::min(totalMs - 500.0, pStart + 20000.0);
                if (pEnd <= pStart) pStart = pEnd = 0;  // very short: loop the whole song
            }
        }
        return std::make_unique<LoopSource>(std::move(s), pStart, pEnd, 1000);
    };
    try {
        if (it->foreign()) {
            // W12F-11 (#173, #189): opening it (a Rock Band mogg read and
            // AES-decrypted whole, its length scanned, the window sought) ran
            // in the UI frame and stalled the list; a worker opens it, and
            // pollPreview plays it if the cursor is still on the song. The
            // preview playing meanwhile goes on until then.
            previewWant_ = songId;
            ++previewAsks_;
            const ForeignLibrary* lib = &foreignLib_;
            previewLoader_.request(songId, [lib, info = *it, open](const std::atomic<bool>&) {
                const uint64_t t0 = SDL_GetTicksNS();
                auto s = open(loadForeignAudio(*lib, info), info);
                SDL_Log("song_preview %s: opened in %.0f ms (worker)", info.id.c_str(), double(SDL_GetTicksNS() - t0) / 1e6);
                return s;
            });
            return;
        }
        mixer_.play(open(std::make_unique<VorbisStream>(data_->read(it->audio.moggPath)), *it), mixerTracks(it->audio), 0);
        music_ = Music::Preview;
    } catch (const std::exception& e) {
        SDL_Log("song_preview %s: %s", songId.c_str(), e.what());
    }
}

// Once a frame: a foreign preview the worker opened plays if it is still the
// one wanted (no song started, the cursor still on it).
void App::pollPreview() {
    std::string id;
    std::unique_ptr<AudioSource> s;
    if (!previewLoader_.poll(id, s) || !s || id != previewWant_ || player_) return;
    previewWant_.clear();
    auto it = std::find_if(songs_.begin(), songs_.end(), [&](const SongInfo& x) { return x.id == id; });
    if (it == songs_.end()) return;
    mixer_.play(std::move(s), mixerTracks(it->audio), 0);
    music_ = Music::Preview;
}

void App::menuMusic(bool on) {
    if (player_) return;
    if (!on) {
        if (music_ == Music::Menu) stopMusic();
        return;
    }
    if (music_ == Music::Menu) return;
    // config/synth.dta (metamusic (volume -6) (music metaloop1_warpigs ...)):
    // a random loop from sfx/streams.
    static const char* const kLoops[] = {"metaloop1_warpigs", "metaloop2_psycho", "metaloop3_whowas", "metaloop_artillery", "metaloop_crowns",
                                         "metaloop_ftk", "metaloop_hoods", "metaloop_rawdog", "metaloop_voivod"};
    const std::string name = kLoops[SDL_GetTicks() % (sizeof kLoops / sizeof kLoops[0])];
    try {
        auto s = std::make_unique<VorbisStream>(data_->read("sfx/streams/" + name + ".mogg"));
        const int ch = s->channels();
        std::vector<Mixer::Track> tracks(static_cast<size_t>(ch));
        for (int c = 0; c < ch; ++c) tracks[size_t(c)].pan = ch == 2 ? (c == 0 ? -1.0f : 1.0f) : 0.0f, tracks[size_t(c)].volume = 0.5f;
        mixer_.play(std::make_unique<LoopSource>(std::move(s), 0, 0, 0), tracks, 0);
        music_ = Music::Menu;
    } catch (const std::exception& e) {
        SDL_Log("meta_music %s: %s", name.c_str(), e.what());
    }
}

void App::metaBackgroundSfx() {
    constexpr double kMinDelay = 10, kMaxDelay = 20;  // config/synth.dta background_sfx
    const double now = double(SDL_GetTicksNS()) / 1e9;
    if (music_ != Music::Menu) {
        metaSfxDue_ = -1;
        return;
    }
    const double delay = kMinDelay + (kMaxDelay - kMinDelay) * double(SDL_randf());  // RandomFloat(min, max) 0x822A1440 [C]
    if (metaSfxDue_ < 0) metaSfxDue_ = now + delay;
    else if (now >= metaSfxDue_) {
        synth_->play("meta_people");
        metaSfxDue_ = now + delay;
    }
}

void App::creditsMusic(bool on) {
    if (player_) return;
    if (!on) {
        if (music_ == Music::Credits) stopMusic();
        return;
    }
    try {
        auto s = std::make_unique<VorbisStream>(data_->read("sfx/streams/credits.mogg"));
        // Channels 0 / 2 left, 1 / 3 right (CreditsPanel 0x8229B310) [C].
        std::vector<Mixer::Track> tracks(static_cast<size_t>(s->channels()));
        for (size_t c = 0; c < tracks.size(); ++c) tracks[c].pan = c % 2 ? 1.0f : -1.0f, tracks[c].volume = 0.8f;
        mixer_.play(std::make_unique<LoopSource>(std::move(s), 0, 0, 0), tracks, 0);
        music_ = Music::Credits;
    } catch (const std::exception& e) {
        SDL_Log("credits music: %s", e.what());
    }
}

void App::playMovie(const std::string& name) {
    // Enhanced > Skip Intro: only the boot's intro (cut_scene_screen); Bonus
    // Videos and the rest still play.
    if (skipBootIntro_ && ui_ && ui_->currentScreen() == "cut_scene_screen") {
        SDL_Log("skip intro: movie %s skipped", name.c_str());
        return;
    }
    stopMusic();
    if (name.empty() || !data_) return;
    if (::playMovie(*data_, name, canvas_, mixer_, input_) == WmvPlayer::Result::Quit) running_ = false;
    mixer_.stop();
}

void App::applyOptions(float band, float guitar, float fx, bool lefty0, bool lefty1, int syncOffsetMs) {
    // The sound effects volume: the options' index (fx x 11) through
    // config/sound.dta's slider dB table.
    // GH2 passes it as the volume of its game sounds (play_game_sfx, the
    // crowd's reactions), not to every sound (audio/synth.h).
    fxVolumeDb_ = data_ ? Synth::optionsVolumeDb(*data_, int(std::lround(fx * 11.0f))) : 20.0f * std::log10(std::max(fx, 1e-5f));
    if (synth_) synth_->setFxVolumeDb(fxMuted_ ? -96.0f : fxVolumeDb_);
    bandVolume_ = band, guitarVolume_ = guitar;
    // The sliders act at once on the song or preview playing (0x822B0F40 ->
    // 0x822CE830 / 0x822CE938) [C].
    mixer_.setPartVolumes(band, guitar);
    syncOffsetMs_ = syncOffsetMs;
    if (!SDL_getenv("GD02_LEFTY")) input_.setLefty(lefty0, lefty1);
}

// ---- the Enhanced Options (ui/enhanced_panel.h)

namespace {

std::string enhancedPath() {
    const char* dir = SDL_getenv("GD02_SAVE_DIR");
    return (dir && *dir ? std::string(dir) : prefDir()) + "enhanced.json";
}

}  // namespace

// enhanced.json as loadEnhanced reads it (its format, migrateEnhanced: a
// backend this build cannot offer is gone), the two backends only.
void latchStartupBackends() {
    StartupBackends& b = startupBackends();
    b = StartupBackends{};
    b.latched = true;
    std::ifstream f(enhancedPath(), std::ios::binary);
    if (!f) return;
    std::stringstream ss;
    ss << f.rdbuf();
    try {
        Json j = Json::parse(ss.str());
        if (j.type != Json::Type::Object || j["format"].str() != "gd02-enhanced") return;
        ui::migrateEnhanced(j);
        for (auto [key, out] : {std::pair<const char*, std::string*>{"graphics_backend", &b.graphics}, {"audio_backend", &b.audio}}) {
            const ui::EnhancedSetting* e = ui::enhancedSetting(key);
            if (j.has(key) && e && ui::enhancedValid(*e, j[key].str())) *out = j[key].str();
        }
    } catch (const std::exception&) {
    }
}

void prepareWalkDirs() {
    // No videos, a fresh save of its own, its song settings.
    // GD02_WALK_MOVIES=1 (the skip_intro walk): the videos play.
    if (!SDL_getenv("GD02_WALK_MOVIES")) SDL_setenv_unsafe("GD02_SKIP_MOVIES", "1", 1);
    static std::string dir;
    if (!dir.empty()) return;
    dir = (std::filesystem::temp_directory_path() / ("gd02-walk-" + std::to_string(SDL_GetTicksNS()))).string() + "/";
    std::filesystem::create_directories(dir);
    SDL_setenv_unsafe("GD02_SAVE_DIR", dir.c_str(), 1);
    // GD02_WALK_ENHANCED_SEED=<json>: the walk's enhanced.json before the game reads it.
    if (const char* seed = SDL_getenv("GD02_WALK_ENHANCED_SEED"); seed && *seed) std::ofstream(dir + "enhanced.json") << seed << "\n";
    // Export / Load User Files answer with a folder of the walk's own.
    static std::string files;
    files = dir + "user-files/";
    std::filesystem::create_directories(files);
    SDL_setenv_unsafe("GD02_DIALOG", files.c_str(), 1);
}

namespace {

// The handheld column of the defaults: the Steam Deck download
// (-DGD02_STEAM_DECK=ON, in enhancedProfile) and a launcher that sees a
// Deck (GD02_HANDHELD=1, module_entry.cpp). Saved settings still win.
bool handheldHost() {
    const char* h = SDL_getenv("GD02_HANDHELD");
    return h && h[0] == '1';
}

// Export User Files' names (gd01's GD01-user-*.json).
constexpr const char* kSettingsFile = "GD02-user-settings.json";
constexpr const char* kProgressFile = "GD02-user-progress.json";
// The Gamepad menu's Export / Import (gd01's GD01-controllers.json).
constexpr const char* kControllersFile = "GD02-controllers.json";

// A file dialog's answer (SDL_DialogFileCallback may run on another thread).
struct DialogRequest {
    std::mutex* mutex;
    std::vector<std::pair<std::string, std::string>>* results;
    std::string action;
};
void SDLCALL dialogDone(void* user, const char* const* files, int) {
    std::unique_ptr<DialogRequest> req(static_cast<DialogRequest*>(user));
    std::lock_guard<std::mutex> lock(*req->mutex);
    req->results->push_back({req->action, files && files[0] ? files[0] : ""});
}

}  // namespace

void App::loadEnhanced() {
    enhanced_ = Json::object();
    std::ifstream f(enhancedPath(), std::ios::binary);
    if (f) {
        std::stringstream ss;
        ss << f.rdbuf();
        try {
            Json j = Json::parse(ss.str());
            if (j.type == Json::Type::Object && j["format"].str() == "gd02-enhanced") {
                ui::migrateEnhanced(j);  // 0.1.7 and older values
                enhanced_ = j;
            }
        } catch (const std::exception& e) {
            SDL_Log("enhanced options: %s: %s (the defaults are used)", enhancedPath().c_str(), e.what());
        }
    }
    applyEnhanced();
}

// enhanced.json's HDR value, read before the window exists (True HDR picks its surface then).
std::string App::savedHdrMode() {
    std::ifstream f(enhancedPath(), std::ios::binary);
    if (!f) return "none";
    std::stringstream ss;
    ss << f.rdbuf();
    try {
        Json j = Json::parse(ss.str());
        if (j.type != Json::Type::Object || j["format"].str() != "gd02-enhanced") return "none";
        const ui::EnhancedSetting* e = ui::enhancedSetting("hdr");
        const std::string v = j.has("hdr") ? j["hdr"].str() : "none";
        return e && ui::enhancedValid(*e, v) ? v : "none";
    } catch (const std::exception&) {
        return "none";
    }
}

// Enhanced > HDR's "Now:" line: what the image is doing, and why True HDR
// fell back to Emulated when it did (universal_mechanisms.md "HDR").
std::string App::hdrStatus() {
    const std::string mode = enhancedValue("hdr");
    if (enhancedValue("no_effects") == "on" && mode != "none") return "off: Remove All Effects is on";
    if (mode == "emulated") return "Emulated: HDR rendering tone mapped to your screen";
    if (mode != "true") return "";
    std::string why;
    if (hdrSurface_ == hdr::Surface::Sdr) {
        why = !hdrReason_.empty() ? "unavailable: " + hdrReason_ : "takes effect the next time the game starts";
    } else {
        const std::string live = canvas_.renderer().device().hdrStatus();
        if (live.rfind("off:", 0) != 0) return "True HDR: " + live;
        why = live.substr(5);
    }
    return "True HDR " + why + ". Using Emulated.";
}

std::string App::enhancedValue(const std::string& key) {
    if (key == "hdr_status") return hdrStatus();  // read-only, for the HDR help
    if (key == "graphics_backend_now") return graphicsBackendNow();  // read-only: what draws (after a fallback)
    if (key == "audio_backend_now") return audioBackendNow();        // read-only: what plays
    const ui::EnhancedSetting* e = ui::enhancedSetting(key);
    if (!e) return {};
    if (enhanced_.has(key))
        if (const std::string& v = enhanced_[key].str(); ui::enhancedValid(*e, v)) return v;
    return ui::enhancedDefault(key, handheldHost());  // unset or not valid: the build's default
}

void App::windowToMenu(float wx, float wy, float& mx, float& my) const {
    int ww = 0, wh = 0;
    SDL_GetWindowSize(window_, &ww, &wh);
    // Letterboxed or stretched as the picture is (Enhanced > Screen Fit, W12F-20).
    gd::core::render::toLogical(wx, wy, float(std::max(ww, 1)), float(std::max(wh, 1)), 1280.0f, 720.0f, mx, my);
}

void App::walkWindowSize(int w, int h) {
    if (!window_) return;
    SDL_SetWindowFullscreen(window_, false);
    SDL_SetWindowSize(window_, w, h);
    SDL_SyncWindow(window_);
}

std::string App::screenFitCheck(const std::string& mode) {
    namespace cr = gd::core::render;
    const bool stretch = mode == "stretch";
    std::string bad;
    if (enhancedValue("screen_fit") != mode || cr::screenFit() != cr::screenFitFromString(mode)) bad += " the setting is not applied;";
    int winW = 0, winH = 0;
    SDL_GetWindowSize(window_, &winW, &winH);
    if (winW * 9 <= winH * 16) bad += " the window " + std::to_string(winW) + "x" + std::to_string(winH) + " is not wider than 16:9;";
    gfx::Renderer& r = canvas_.renderer();
    int ww = 0, wh = 0, x = 0, y = 0, w = 0, h = 0;
    r.device().drawableSize(ww, wh);
    r.pictureRect(x, y, w, h);
    const cr::FitRect want = cr::fitRect(ww, wh, 1280.0f, 720.0f, stretch ? cr::ScreenFit::Stretch : cr::ScreenFit::Fit);
    if (x != want.x || y != want.y || w != want.w || h != want.h) bad += " the picture is not where it should be;";
    if (stretch && (x != 0 || y != 0 || w != ww || h != wh)) bad += " the picture is not the whole window;";
    // The pointer (mouse and touch): stretch, the window's corners at the
    // menu's; fit, the bar's inner edge at x 0.
    float ax = 0, ay = 0, bx = 0, by = 0;
    const float edge = stretch ? 0.0f : (float(winW) - float(winH) * 1280.0f / 720.0f) * 0.5f;
    windowToMenu(edge, 0, ax, ay);
    windowToMenu(float(winW) - edge, float(winH), bx, by);
    if (std::fabs(ax) > 1 || std::fabs(ay) > 1 || std::fabs(bx - 1280) > 1 || std::fabs(by - 720) > 1) bad += " the pointer does not follow the picture;";
    // The frame read back, the whole window: black bars (fit) or drawn sides (stretch).
    float left = -1, right = -1;
    int fw = 0, fh = 0;
    canvas_.flush();
    if (SDL_Surface* raw = r.device().readPixels(0, 0, ww, wh)) {
        if (SDL_Surface* px = SDL_ConvertSurface(raw, SDL_PIXELFORMAT_RGBA32)) {
            const int band = std::max(1, px->w * 3 / 100);
            auto drawn = [&](int x0) {
                int n = 0, all = 0;
                for (int yy = 0; yy < px->h; yy += 2)
                    for (int xx = x0; xx < x0 + band; xx += 2) {
                        const Uint8* c = static_cast<const Uint8*>(px->pixels) + size_t(yy) * size_t(px->pitch) + size_t(xx) * 4;
                        ++all, n += std::max({c[0], c[1], c[2]}) > 12;
                    }
                return all ? float(n) / float(all) : 0.0f;
            };
            fw = px->w, fh = px->h, left = drawn(0), right = drawn(px->w - band);
            SDL_DestroySurface(px);
        }
        SDL_DestroySurface(raw);
    }
    if (fw != ww || fh != wh) bad += " the frame could not be read back;";
    else if (stretch ? !(left > 0.05f && right > 0.05f) : !(left == 0 && right == 0))
        bad += stretch ? " the frame's sides are black;" : " the frame has no black side bars;";
    SDL_Log("walk: screen fit %s: window %dx%d, drawable %dx%d, picture %d,%d %dx%d, pointer (%.1f,%.1f)..(%.1f,%.1f) from x %.0f, "
            "frame %dx%d sides drawn %.2f / %.2f%s",
            mode.c_str(), winW, winH, ww, wh, x, y, w, h, double(ax), double(ay), double(bx), double(by), double(edge), fw, fh,
            double(left), double(right), bad.empty() ? "" : (" -" + bad).c_str());
    return bad;
}

void App::setEnhancedValue(const std::string& key, const std::string& value) {
    if (key == "restart_now") {  // not a setting: Enhanced's Restart Now
        restart_ = true, running_ = false;
        return;
    }
    const ui::EnhancedSetting* e = ui::enhancedSetting(key);
    if (!e || !ui::enhancedValid(*e, value)) return;
    enhanced_.set(key, Json::string(value));
    saveEnhanced();
    applyEnhanced();  // every setting takes effect at once
}

// Written atomically, as the save (ui/career.h).
void App::saveEnhanced() {
    enhanced_.set("format", Json::string("gd02-enhanced"));
    enhanced_.set("settings_version", Json::number(ui::kEnhancedVersion));  // GDALL-050: no second migration
    const std::string path = enhancedPath(), tmp = path + ".tmp";
    std::error_code ec;
    if (const std::filesystem::path dir = std::filesystem::path(path).parent_path(); !dir.empty()) std::filesystem::create_directories(dir, ec);
    {
        std::ofstream f(tmp, std::ios::binary | std::ios::trunc);
        f << enhanced_.dump(1) << "\n";
    }
    std::filesystem::rename(tmp, path, ec);
    if (ec) SDL_Log("enhanced options: cannot write %s: %s", path.c_str(), ec.message().c_str());
}

// Enhanced > MODES (a preset, once; every option stays editable), Export /
// Load User Files and the Gamepad menu's Export / Import (gd01's App::userFiles).
void App::enhancedAction(const std::string& action) {
    userFilesStatus_.clear();
    if (action.rfind("mode_", 0) == 0) {
        const auto preset = ui::enhancedPreset(action.substr(5));
        for (const auto& [key, value] : preset) enhanced_.set(key, Json::string(value));
        saveEnhanced();
        applyEnhanced();
        userFilesStatus_ = preset.empty() ? "" : "Mode applied";
        SDL_Log("enhanced options: %s %s", action.c_str(), userFilesStatus_.c_str());
        return;
    }
    if (action != "export" && action != "load_settings" && action != "load_progress" && action != "export_controllers" &&
        action != "import_controllers")
        return;
    // Development aid: GD02_DIALOG=<path> answers the dialog at once (the
    // walk tests); a folder answers the load dialogs with its exported file.
    if (const char* forced = SDL_getenv("GD02_DIALOG")) {
        std::string path = forced;
        std::error_code ec;
        if (action != "export" && action != "export_controllers" && std::filesystem::is_directory(path, ec))
            path = (std::filesystem::path(path) / (action == "load_settings" ? kSettingsFile : action == "import_controllers" ? kControllersFile
                                                                                                                         : kProgressFile)).string();
        std::lock_guard<std::mutex> lock(dialogMutex_);
        dialogResults_.push_back({action, path});
        return;
    }
    auto* req = new DialogRequest{&dialogMutex_, &dialogResults_, action};
    if (action == "export" || action == "export_controllers") {
        SDL_ShowOpenFolderDialog(dialogDone, req, window_, nullptr, false);
    } else {
        static const SDL_DialogFileFilter kJson[] = {{"GD02 user files", "json"}};
        SDL_ShowOpenFileDialog(dialogDone, req, window_, kJson, 1, nullptr, false);
    }
}

void App::pollUserFiles() {
    std::vector<std::pair<std::string, std::string>> done;
    {
        std::lock_guard<std::mutex> lock(dialogMutex_);
        done.swap(dialogResults_);
    }
    for (const auto& [action, path] : done) {
        if (path.empty()) continue;  // cancelled
        if (action == "export") exportUserFiles(path);
        else if (action == "export_controllers")  // the Gamepad menu's Export
            userFilesStatus_ = input_.exportTo((std::filesystem::path(path) / kControllersFile).string()) ? std::string("Exported to ") + kControllersFile
                                                                                                         : "Could not write the controllers file";
        else if (action == "import_controllers")  // the Gamepad menu's Import
            userFilesStatus_ = input_.importFrom(path) ? "Controllers loaded" : "Could not load that controllers file";
        else if (action == "load_settings") userFilesStatus_ = importSettings(path) ? "Settings loaded" : "Could not load that settings file";
        else if (action == "load_progress") userFilesStatus_ = importProgress(path) ? "Progress loaded" : "Could not load that progress file";
        SDL_Log("enhanced options: %s: %s", action.c_str(), userFilesStatus_.c_str());
    }
}

// GD02-user-settings.json: every Enhanced Option (its value or default);
// GD02-user-progress.json: the career save (bands, progress, high scores).
void App::exportUserFiles(const std::string& dir) {
    std::string base = dir;
    if (!base.empty() && base.back() != '/' && base.back() != '\\') base += '/';
    Json all = Json::object();
    all.set("format", Json::string("gd02-enhanced"));
    all.set("settings_version", Json::number(ui::kEnhancedVersion));
    for (const ui::EnhancedSetting& e : ui::enhancedSettings()) all.set(e.key, Json::string(enhancedValue(e.key)));
    bool ok = false;
    {
        std::ofstream out(base + kSettingsFile, std::ios::binary | std::ios::trunc);
        out << all.dump(1) << "\n";
        ok = bool(out);
    }
    if (ui_) {
        std::ofstream out(base + kProgressFile, std::ios::binary | std::ios::trunc);
        out << ui_->career().toJson().dump(1) << "\n";
        ok = ok && bool(out);
    }
    userFilesStatus_ = ok ? "Exported to " + dir : "Could not write to " + dir;
}

// Each known setting with a value it takes is kept; anything odd or missing
// gets its default. Applied and saved at once.
bool App::importSettings(const std::string& file) {
    std::ifstream in(file, std::ios::binary);
    if (!in) return false;
    Json j;
    try {
        j = Json::parse(std::string((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>()));
    } catch (const std::exception& ex) {
        SDL_Log("load user settings %s: %s", file.c_str(), ex.what());
        return false;
    }
    if (j.type != Json::Type::Object) return false;
    ui::migrateEnhanced(j);  // a file exported by 0.1.7 or older
    Json next = Json::object();
    for (const ui::EnhancedSetting& e : ui::enhancedSettings()) {
        if (!j.has(e.key)) continue;
        const Json& v = j[e.key];
        if (v.type == Json::Type::String && ui::enhancedValid(e, v.str())) next.set(e.key, v);
        else SDL_Log("load user settings: %s is not valid, keeping the default", e.key);
    }
    enhanced_ = std::move(next);
    saveEnhanced();
    applyEnhanced();
    return true;
}

// The progress replaces the career save (Career::fromJson checks it) and
// is written at once, with The Glitches as every save has them.
bool App::importProgress(const std::string& file) {
    if (!ui_) return false;
    std::ifstream in(file, std::ios::binary);
    if (!in) return false;
    Career c;
    try {
        if (!c.fromJson(Json::parse(std::string((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>())))) return false;
    } catch (const std::exception& ex) {
        SDL_Log("load user progress %s: %s", file.c_str(), ex.what());
        return false;
    }
    c.glitchesLook = ui_->career().glitchesLook;
    c.ensureGlitches();
    ui_->career() = c;
    std::string error;
    if (!ui_->saveFile().write(ui_->career(), error)) SDL_Log("load user progress: cannot save: %s", error.c_str());
    return true;
}

// Puts the Enhanced Options in effect (at start and on every change), as gd01's App::applyEnhanced.
void App::applyEnhanced() {
    auto on = [&](const char* key) { return enhancedValue(key) == "on"; };
    fpsCounter_ = on("fps_counter");
    audioOffsetMs_ = std::atoi(enhancedValue("audio_offset").c_str());
    videoOffsetMs_ = std::atoi(enhancedValue("video_offset").c_str());
    if (player_) player_->setCalibrationMs(calibrationMs());
    if (player2_) player2_->setCalibrationMs(calibrationMs());
    gfx::RenderDevice& dev = canvas_.renderer().device();
    dev.setInternalHeight(std::clamp(std::atoi(enhancedValue("internal_res").c_str()), 0, 4320));
    auto frameCap = [&] { return enhancedValue("max_fps") == "unlimited" ? 0 : std::clamp(std::atoi(enhancedValue("max_fps").c_str()), 30, 1000); };
    if (!SDL_getenv("GD02_FPS")) dev.setFrameCap(frameCap());
    // Controls: touch (always on on Android); Rock Band guitars and gamepads
    // always play (universal_mechanisms.md: no switches since 0.1.8).
#ifdef __ANDROID__
    input_.setTouch(true);
#else
    input_.setTouch(on("touch"));
    input_.setShakeWhammy(on("shake_whammy"));
#endif
    input_.setRockBand(true);
    input_.setGamepadPlay(true);
    // Enhanced > Screen Fit (W12F-20, #150): the picture letterboxed or the
    // whole window; Renderer::pictureRect and the mouse / touch mapping follow it.
    gd::core::render::screenFit() = gd::core::render::screenFitFromString(enhancedValue("screen_fit"));
    // Sharper Text and Sprites: the menus' textures made from now on.
    if (ui_ && ui_->sceneCache()) ui_->sceneCache()->setEnhance(on("sharp_ui"));
    applyEnhancedLook();
    // Screen mode: windowed, fullscreen (the display's mode at the desktop
    // size) or borderless (fullscreen at the desktop's own mode).
    std::string mode = enhancedValue("screen_mode");
#ifdef __ANDROID__
    mode = "borderless";  // always full screen on phones
#endif
    // RecompLauncher's Big Picture mode (GD02_FULLSCREEN=1, module_entry.cpp):
    // Windowed counts as Full Screen (No Border) for this run; the saved
    // setting stays.
    if (const char* fs = SDL_getenv("GD02_FULLSCREEN"); fs && std::string(fs) == "1" && mode == "windowed") {
        if (screenModeApplied_ != "borderless") SDL_Log("gd02: full screen (RecompLauncher Big Picture): Windowed is not used this run");
        mode = "borderless";
    }
    if (window_ && mode != screenModeApplied_) {
        bool ok = true;
        if (mode == "windowed") {
            ok = SDL_SetWindowFullscreen(window_, false);
        } else {
            const SDL_DisplayMode* fullMode = nullptr;
            SDL_DisplayMode closest;
            if (mode == "fullscreen") {
                const SDL_DisplayID display = SDL_GetDisplayForWindow(window_);
                if (const SDL_DisplayMode* desk = SDL_GetDesktopDisplayMode(display);
                    desk && SDL_GetClosestFullscreenDisplayMode(display, desk->w, desk->h, desk->refresh_rate, true, &closest))
                    fullMode = &closest;
            }
            ok = SDL_SetWindowFullscreenMode(window_, fullMode) && SDL_SetWindowFullscreen(window_, true);
        }
        if (!ok) SDL_Log("enhanced options: screen mode %s: %s", mode.c_str(), SDL_GetError());
        // The first time only when not windowed (the window opens windowed).
        screenModeApplied_ = mode;
        if (!SDL_getenv("GD02_FPS")) dev.setFrameCap(frameCap());  // the new mode's refresh rate
    }
}

// The Enhanced Options that change the picture, on the renderer's post
// chain, the camera director and the particles (and, through
// enhancedLook_, the venue's extra lights and shadows each frame).
void App::applyEnhancedLook() {
    auto v = [&](const char* key) { return enhancedValue(key); };
    auto on = [&](const char* key) { return v(key) == "on"; };
    auto level = [&](const char* key, std::initializer_list<const char*> values) {
        int i = 0;
        for (const char* x : values) {
            if (v(key) == x) return i;
            ++i;
        }
        return 0;
    };
    const bool none = on("no_effects");  // Remove All Effects
    gfx::PostSettings p;
    if (!none) {
        p.bokeh = level("bokeh", {"none", "light", "medium", "strong", "stronger"});
        const std::string aa = v("antialiasing");
        p.aa = aa == "fxaa" ? gfx::PostSettings::AA::Fxaa : aa == "ssaa" ? gfx::PostSettings::AA::Ssaa : aa == "taa" ? gfx::PostSettings::AA::Taa : gfx::PostSettings::AA::None;
        p.fsr1 = v("ai_upscaling") == "fsr1";
        const std::string q = v("ai_upscaling_mode");
        p.fsrScale = q == "performance" ? 0.5f : q == "balanced" ? 1 / 1.7f : 1 / 1.5f;
        if (p.fsr1 && p.aa == gfx::PostSettings::AA::Ssaa) p.aa = gfx::PostSettings::AA::None;  // SSAA does not combine with an upscaler (gd01)
        // The doc's ranges (universal_mechanisms.md 1.2.2), weakest first.
        p.bloom = level("bloom", {"none", "original", "2x", "3x"});
        p.cinematic = on("cinematic_color");
        p.grade = level("color_grade", {"off", "warm", "cold", "vintage", "noir", "neon", "sepia"});
        p.grain = level("film_grain", {"none", "light", "medium", "strong", "stronger"});
        p.chromatic = level("chromatic", {"none", "light", "medium", "strong"});
        p.ssao = level("ssao", {"none", "light", "medium", "strong", "stronger"});
        p.sharpen = level("sharpening", {"off", "low", "high"});
        p.starBlur = level("star_blur", {"none", "light", "medium", "strong", "stronger"});
        // HDR: True HDR needs the window's HDR surface (made at start); without it, Emulated.
        p.hdr = level("hdr", {"none", "emulated", "true"});
    } else {
        p.original = false, p.bokeh = 0;
    }
    canvas_.renderer().post().setSettings(p);
    // True HDR output levels (#80): paper white and the black floor, in nits,
    // clamped to the menu's range; they reach the device's scRGB / PQ pass.
    const float hdrWhiteNits = float(std::clamp(std::atoi(v("hdr_white").c_str()), 80, 480));
    const float hdrBlackNits = std::clamp(float(std::atof(v("hdr_black").c_str())), 0.0f, 1.0f);
    canvas_.renderer().device().setHdrUserLevels(hdrWhiteNits, hdrBlackNits);
    if (hdrWhiteNits != hdrWhiteApplied_ || hdrBlackNits != hdrBlackApplied_) {
        hdrWhiteApplied_ = hdrWhiteNits, hdrBlackApplied_ = hdrBlackNits;
        SDL_Log("hdr: levels white %.0f nits, black %.2f nits", double(hdrWhiteNits), double(hdrBlackNits));
    }
    if (const std::string mode = none ? "none" : v("hdr"); mode != hdrApplied_) {
        hdrApplied_ = mode;
        const std::string st = hdrStatus();
        SDL_Log("hdr: mode %s%s", mode.c_str(), st.empty() ? "" : (" - " + st).c_str());
    }
    gfx::ParticleRenderer::setEnabled(v("particles") != "none");
    gfx::ParticleRenderer::setRate(v("particles") == "2x" ? 2.0f : 1.0f);
    if (director_) director_->setShake(!on("no_shaky_cam") && !none);
    enhancedLook_.shadowsAll = on("shadows_all");
    enhancedLook_.moreLights = level("more_lights", {"none", "1.5x", "2x", "2.5x"});
    enhancedLook_.lightDust = level("light_dust", {"none", "1.5x", "2x", "2.5x"});
    if (venueView_) venueView_->setEnhancedLook(enhancedLook_);
}

// What this frame's port effects need from the venue (render/enhanced_fx.h):
// the camera, the time and Star Power's blur (eased in and out).
void App::enhancedFrame(gfx::Renderer& r) {
    gfx::PostFrame f;
    if (venueView_) {
        gfx::Camera c = venueView_->camera();
        c.jitterX = c.jitterY = 0;
        f.viewProj = c.viewProj(false);
        f.hasCamera = true;
    }
    f.timeSec = float(double(SDL_GetTicksNS()) / 1e9);
    const bool sp = !backdrop_ && ((player_ && player_->starPowerActive()) || (player2_ && player2_->starPowerActive()));
    const double now = double(SDL_GetTicksNS()) / 1e9;
    const float dt = starBlurAt_ > 0 ? float(std::clamp(now - starBlurAt_, 0.0, 0.1)) : 0.0f;
    starBlurAt_ = now;
    starBlur_ = std::clamp(starBlur_ + (sp ? dt / 0.4f : -dt / 0.6f), 0.0f, 1.0f);  // in over 0.4 s, out over 0.6 s
    f.starBlur = starBlur_;
    r.post().setFrame(f);
}

void App::updateTouchLanes() {
    for (int p = 0; p < 2; ++p) {
        Input::TouchLanes l;
        const TrackView* tv = p == 0 ? track_.get() : track2_.get();
        if (tv && (p == 0 || player2_)) l.active = tv->lanes(l.nearX, l.nearY, l.farX, l.farY);
        input_.setTouchLanes(p, l);
    }
}

// The on-screen buttons (Input::touchButtons, menu units): a translucent
// disc with an arrow, or START, in the canvas's 1280 x 720 [I: gd01's look].
void App::drawTouchButtons() {
    const std::vector<Input::TouchButton> buttons = input_.touchButtons();
    if (buttons.empty() || (ui_ && ui_->headless())) return;
    canvas_.flush();
    std::vector<Vertex> v;
    auto tri = [&](float ax, float ay, float bx, float by, float cx, float cy, SDL_Color c) {
        for (auto [x, y] : {std::pair{ax, ay}, std::pair{bx, by}, std::pair{cx, cy}}) v.push_back({x, y, 0, 0, 0, c.r, c.g, c.b, c.a});
    };
    for (const Input::TouchButton& b : buttons) {
        constexpr int kSeg = 32;
        for (int i = 0; i < kSeg; ++i) {
            const float a0 = float(i) / kSeg * 6.2831853f, a1 = float(i + 1) / kSeg * 6.2831853f;
            tri(b.x, b.y, b.x + b.r * std::cos(a0), b.y + b.r * std::sin(a0), b.x + b.r * std::cos(a1), b.y + b.r * std::sin(a1), {0, 0, 0, 110});
        }
        const SDL_Color w{255, 255, 255, 200};
        const float k = b.r * 0.45f;
        if (b.action == Action::Up) tri(b.x - k, b.y + k * 0.5f, b.x + k, b.y + k * 0.5f, b.x, b.y - k * 0.7f, w);
        else if (b.action == Action::Down) tri(b.x - k, b.y - k * 0.5f, b.x + k, b.y - k * 0.5f, b.x, b.y + k * 0.7f, w);
    }
    if (!v.empty()) canvas_.draw(v.data(), v.size(), 0, Blend::Alpha);
    for (const Input::TouchButton& b : buttons)
        if (b.action == Action::Start) canvas_.textCentered(b.x, b.y - 4, 1, {255, 255, 255, 220}, b.y < 100 ? "II" : "START");
}

int App::enhancedState(const std::string& key) {
    gfx::PostFx& post = canvas_.renderer().post();
    const gfx::EnhancedFx* fx = post.enhanced();
    const gfx::EnhancedLights* lights = venueView_ ? venueView_->enhancedLights() : nullptr;
    if (key == "particles") return gfx::ParticleRenderer::enabled() ? 1 : 0;
    if (key == "particle_rate") return int(gfx::ParticleRenderer::rate() * 10 + 0.5f);  // x10
    if (key == "shake") return director_ ? (director_->shake() ? 1 : 0) : -1;
    if (key == "touch") return input_.touch() ? 1 : 0;
    if (key == "rockband") return input_.rockBand() ? 1 : 0;
    if (key == "xinput") return input_.gamepadPlay() ? 1 : 0;
    if (key == "sharp_ui") return ui_ && ui_->sceneCache() ? (ui_->sceneCache()->enhancing() ? 1 : 0) : -1;
    if (key == "post_original") return post.settings().original ? 1 : 0;
    if (key == "fx_on") return post.settings().any() ? 1 : 0;
    if (key == "hdr") return post.settings().hdr;
    if (key == "post_dof") return post.lastDof() ? 1 : 0;
    if (key == "post_key") return int(post.lastKey());
    if (key == "fx_frames") return fx ? fx->frames() : 0;
    if (key.rfind("fx:", 0) == 0) {
        if (!fx) return 0;
        const std::vector<std::string>& passes = fx->lastPasses();
        return std::find(passes.begin(), passes.end(), key.substr(3)) != passes.end() ? 1 : 0;
    }
    if (key == "shadows") return lights ? lights->shadowsDrawn() : 0;
    if (key == "beams") return lights ? lights->beamsDrawn() : 0;
    if (key == "motes") return lights ? lights->motesDrawn() : 0;
    if (key == "calibration_ms") return int(calibrationMs());
    return -1;
}

// Enhanced Options only: the graphics and audio backends this run uses (after
// any fallback to local), in small white text above the FPS counter
// (universal-menus.md "Backends"); GH2's help bar legend sits beside the
// counter and reaches its left, so the label stays on the line above it even
// when the counter is off. A chosen one that could not start shows as "local (<name>
// could not start)".
void App::drawBackendLabel() {
    if (!ui_ || ui_->headless() || player_ || ui_->currentScreen() != "enhanced_options_screen") return;
    auto label = [](const std::string& id) -> std::string {
        static const std::map<std::string, std::string> k = {{"sdl3", "SDL3"},          {"vulkan", "Vulkan"}, {"opengl3", "OpenGL3"},
                                                             {"miniaudio", "miniaudio"}, {"openal", "OpenAL"}, {"faudio", "FAudio"}};
        auto it = k.find(id);
        return it == k.end() ? std::string("local") : it->second;
    };
    auto shown = [&](const std::string& running, const std::string& chosen) {
        return label(running) + (chosen != running && label(chosen) != "local" ? " (" + label(chosen) + " could not start)" : "");
    };
    std::string audio = startupBackends().audio;
    if (const char* b = SDL_getenv("GD02_AUDIO_BACKEND"); b && *b) audio = b;
    const std::string s = "Graphics: " + shown(graphicsBackendNow(), startupBackends().graphics) + "   Audio: " + shown(audioBackendNow(), audio);
    const float y = 650;  // above the help bar's legend (SELECT / BACK start at x 205): the counter's own line would run into it
    canvas_.flush();
    ui::ScreenText& t = ui_->screenText();
    t.begin(canvas_.renderer());
    t.draw(canvas_.renderer().materials(), "helveticablack.font", s, 25, y + 2, 18, {0, 0, 0, 0.6f}, 0x41);
    t.draw(canvas_.renderer().materials(), "helveticablack.font", s, 23, y, 18, {1, 1, 1, 0.9f}, 0x41);
}

// Bottom left, in GH2's menu font: the frames drawn a second (averaged).
void App::drawFpsCounter() {
    const uint64_t now = SDL_GetTicksNS();
    if (fpsLastNs_ && now > fpsLastNs_) {
        const double f = 1e9 / double(now - fpsLastNs_);
        fps_ = fps_ <= 0 ? f : fps_ * 0.95 + f * 0.05;
    }
    fpsLastNs_ = now;
    if (!fpsCounter_ || !ui_ || ui_->headless()) return;
    char buf[32];
    std::snprintf(buf, sizeof buf, "%d FPS", int(std::lround(fps_)));
    canvas_.flush();
    ui::ScreenText& t = ui_->screenText();
    t.begin(canvas_.renderer());
    t.draw(canvas_.renderer().materials(), "helveticablack.font", buf, 25, 697, 22, {0, 0, 0, 0.6f}, 0x41);
    t.draw(canvas_.renderer().materials(), "helveticablack.font", buf, 23, 695, 22, {0.2f, 1, 0.3f, 1}, 0x41);
}

// The backdrop: the second venue (venues::names()[1], small1) with the band
// caught a quarter into the first song of its tier, silent and still.
void App::menuBackdrop(bool on) {
    backdropShown_ = on;
    backdropDue_ = on && !backdrop_;  // normally loaded at startup (loadBackdrop)
}

// The backdrop's venue, band and shot. It needs the GL context and the
// game's one world, so it loads on the main thread: at startup, before the
// menus, and again (the next frame, behind the open screen) after a song.
void App::loadBackdrop() {
    if (backdrop_ || player_ || !data_ || songs_.empty() || !ui_ || ui_->headless()) return;
    const uint64_t t0 = SDL_GetTicksNS();
    const std::string venue = venues::names()[1];
    auto b = std::make_unique<Backdrop>();
    for (const SongInfo& s : songs_)
        if (venues::forSong(*data_, s) == venue) {
            b->info = &s;
            break;
        }
    if (!b->info) b->info = &songs_.front();
    if (!loadVenue(venue, VenueVariant::Single)) return;
    try {
        b->song = std::make_unique<Song>(loadChart(*data_, *b->info, rules_));
    } catch (const std::exception& e) {
        SDL_Log("enhanced options: backdrop %s: %s", b->info->id.c_str(), e.what());
        unloadVenue();
        return;
    }
    b->fromMs = b->song->endMs * 0.25f;
    b->driver.reset(b->fromMs);
    backdrop_ = std::move(b);
    // The band first: it enters with the world (World::start), as in a song.
    startBand(*backdrop_->info, *backdrop_->song, true);
    world_->start(false, false);
    world_->message("excitement", {Value::integer(3)});
    // About 1.5 s of the song in fixed steps poses the band and frames the
    // shot; then nothing moves again (gd01's backdrop). A band that has not
    // shown its singer yet gets up to 5 s more: the backdrop must always
    // show the band (GD02-074).
    for (int i = 0; backdrop_ && (i < 45 || (!backdrop_->framed && i < 195)); ++i) updateBackdrop();
    if (!band_) SDL_Log("enhanced options: backdrop %s has no band", venue.c_str());
    else if (backdrop_ && !backdrop_->framed) SDL_Log("enhanced options: backdrop %s: the singer never showed", venue.c_str());
    if (backdrop_) backdrop_->frozen = true, backdropWarm_ = !backdropShown_;
    if (const char* l = SDL_getenv("GD02_UILOG"); l && *l && *l != '0')
        SDL_Log("ui: menu backdrop loaded in %.1f ms", double(SDL_GetTicksNS() - t0) / 1e6);
}

// The backdrop's band is there, the camera on its singer, and the singer's
// head in the right half of the picture (the Enhanced walk's check).
bool App::menuBackdropFramed() {
    if (!backdrop_ || !backdrop_->framed || !band_ || !venueView_) return false;
    scene::Xfm head;
    if (!band_->objectXfm("singer", "bone_head.mesh", head)) return false;
    const gfx::Camera& cam = venueView_->camera();
    const gfx::Mat4 vp = cam.viewProj(false);
    float c[4];
    for (int r = 0; r < 4; ++r) c[r] = vp.at(r, 0) * head.pos[0] + vp.at(r, 1) * head.pos[1] + vp.at(r, 2) * head.pos[2] + vp.at(r, 3);
    return c[3] > 0 && c[0] / c[3] > 0 && c[0] / c[3] < 1 && std::fabs(c[1] / c[3]) < 1;
}

bool App::drawMenuBackdrop() {
    if (!backdrop_ || !backdropShown_ || !worldDraw_) return false;
    drawWorld();
    return true;
}

void App::updateBackdrop() {
    Backdrop& b = *backdrop_;
    if (!world_ || !venueView_ || b.frozen) return;
    b.simMs += 33;
    const float ms = b.fromMs + b.simMs;
    b.driver.update(*world_, *b.song, ms, nullptr, {}, nullptr, {});
    world_->update();
    // The lights: the venue's chorus and verse presets in turn, 20 s each,
    // not the song's cues (their blackouts left the band in the dark).
    if (lighting_) {
        const int part = 0;
        if (part != b.lightPart) {
            b.lightPart = part;
            lighting_->ignoreEvents(true);
            lighting_->setExcitement(3);
            lighting_->setLighting({part % 2 ? "VERSE" : "CHORUS", "CHORUS", "VERSE"}, nullptr, false);
        }
        lighting_->update();
    }
    if (band_) {
        const gfx::Vec3 c = venueView_->camera().position();
        const std::array<float, 3> cam{c.x, c.y, c.z};
        band_->update(world_->seconds(), world_->beats(), &cam);
    }
    // The shot (docs/guidelines/universal_launcher.md, gd01's Enhanced pose): a
    // still close-up of the singer, on the right of the picture beside the
    // options' box, from the audience's side a little to one flank so the
    // rest of the band stands behind and beside them.
    if (!b.framed && band_) {
        scene::Xfm singer, other;
        if (band_->objectXfm("singer", "bone_head.mesh", singer)) {
            b.target = {singer.pos[0], singer.pos[1], singer.pos[2] - 4};
            // The stage's front: from the drummer (at the back) to the
            // singer; else towards the venue's first shot.
            gfx::Vec3 dir = venueView_->camera().position() - b.target;
            if (scene::Xfm drummer; band_->objectXfm("drummer", "bone_head.mesh", drummer))
                dir = gfx::Vec3{singer.pos[0] - drummer.pos[0], singer.pos[1] - drummer.pos[1], 0};
            dir.z = 0;
            if (gfx::dot(dir, dir) < 1e-6f) dir = {0, -1, 0};
            b.dir = gfx::normalize(dir);
            const gfx::Vec3 side{-b.dir.y, b.dir.x, 0};
            float spread = 40;
            for (const char* who : {"guitarist0", "drummer", "bassist"})
                if (band_->objectXfm(who, "bone_head.mesh", other)) {
                    const gfx::Vec3 p{other.pos[0], other.pos[1], other.pos[2]};
                    spread = std::max(spread, std::fabs(gfx::dot(p - b.target, side)));
                }
            b.spread = spread;
            // Close on the singer, with the band behind: about two of the
            // band's half widths away [I: the port's framing].
            b.dist = std::clamp(spread * 2.6f, 140.0f, 220.0f);
            const gfx::Vec3 shot = venueView_->camera().position() - b.target;
            // No farther than the venue's shot of the moment (the audience's
            // fences and rigging stand behind it), but never into the band:
            // a close shot at that moment put the camera inside the singer
            // and the backdrop showed no one.
            b.dist = std::max(110.0f, std::min(b.dist, 0.8f * std::sqrt(shot.x * shot.x + shot.y * shot.y)));
            SDL_Log("enhanced options: backdrop on %s, spread %.0f, distance %.0f", b.info->id.c_str(), spread, b.dist);
            b.framed = true;
        }
    }
    if (b.framed) {
        // Following the singer while the band poses (then frozen).
        if (scene::Xfm singer; band_ && band_->objectXfm("singer", "bone_head.mesh", singer))
            b.target = b.target + (gfx::Vec3{singer.pos[0], singer.pos[1], singer.pos[2] - 4} - b.target) * (1 - std::exp(-0.033f / 0.3f));
        constexpr float kYaw = -0.3f;                 // the camera this far round to the singer's side (radians)
        constexpr float kFocusX = 0.3f, kFocusY = 0.25f;  // where the singer's face lands, in NDC (right, up)
        constexpr float kFov = 0.6f;
        const gfx::Vec3 d{b.dir.x * std::cos(kYaw) - b.dir.y * std::sin(kYaw), b.dir.x * std::sin(kYaw) + b.dir.y * std::cos(kYaw), 0};
        gfx::Vec3 eye = b.target + d * b.dist;
        eye.z = b.target.z + b.dist * 0.06f;
        // Look to the left of and below the singer so the face sits at the focus.
        const float t = std::tan(kFov * 0.5f), aspect = 16.0f / 9.0f;
        const gfx::Vec3 fwd = gfx::normalize(b.target - eye);
        const gfx::Vec3 right = gfx::normalize(gfx::cross(fwd, gfx::Vec3{0, 0, 1}));
        const gfx::Vec3 up = gfx::cross(right, fwd);
        const float range = std::sqrt(gfx::dot(b.target - eye, b.target - eye));
        gfx::Camera cam = gfx::Camera::lookAt(eye, b.target - right * (kFocusX * range * t * aspect) - up * (kFocusY * range * t));
        cam.yFov = kFov;
        venueView_->setCamera(cam);
    }
    venueView_->update();
}

// One frame of the song screen without the menus (--song, the debug list):
// GH2's track and HUD (or the debug highway), then the 2D text on top.
// GD02_PERF=1 (to measure on the Mac): per frame on average over the
// period, where the time goes: update (input, the song, the world, the band,
// the menus' scripts; what is left), draw (building and issuing the draws on
// the CPU), present (the internal frame's blit, the pacing's sleep and
// SDL_GL_SwapWindow, where a driver waits for the GPU or the display) and
// gpu wait (the fence on the frame before last: the GPU is the bottleneck).
void App::logPerf(uint64_t periodNs, int frames, uint64_t maxNs, uint64_t limitNs) {
    gfx::RenderDevice& dev = canvas_.renderer().device();
    const gfx::DevicePerf p = dev.takePerf();
    const double f = double(std::max(frames, 1)), ms = 1e-6;
    const double frameMs = double(periodNs) * ms / f;
    const double drawMs = double(canvas_.drawNs) * ms / f, presentMs = double(p.presentNs) * ms / f, fenceMs = double(p.fenceNs) * ms / f;
    const double limitMs = double(limitNs) * ms / f;
    const double updateMs = std::max(0.0, frameMs - drawMs - presentMs - fenceMs - limitMs);
    int pw = 0, ph = 0, dw = 0, dh = 0;
    SDL_GetWindowSizeInPixels(window_, &pw, &ph);
    dev.drawableSize(dw, dh);
    const double pf = double(std::max(p.frames, 1));
    SDL_Log("perf: %.1f fps (frame %.2f ms, worst %.1f) | update %.2f ms | draw %.2f ms: %.0f draws, %.0f KB uniforms, %.0f KB vertices, "
            "%.0f KB textures, %.1f created | present %.2f ms (pacing %.2f) | gpu wait %.2f ms | window %dx%d px, drawn at %dx%d, display scale %.2f",
            f * 1e9 / double(periodNs), frameMs, double(maxNs) * ms, updateMs, drawMs, double(p.draws) / pf, double(p.uniformBytes) / pf / 1024,
            double(p.bufferBytes) / pf / 1024, double(p.textureBytes) / pf / 1024, double(p.created) / pf, presentMs, double(p.paceNs) * ms / f, fenceMs, pw, ph, dw, dh,
            double(SDL_GetWindowDisplayScale(window_)));
    canvas_.drawNs = 0, canvas_.drawnFrames = 0;
}

void App::drawSong(float t) {
    const bool gh2 = track_ && hud_ && !debugHighway_;
    canvas_.begin(gh2 ? SDL_Color{0, 0, 0, 255} : SDL_Color{12, 10, 16, 255});
    const std::string title = info_->name + " - " + info_->artist + "  [" + difficultyName(static_cast<Difficulty>(difficulty_)) +
                              (bot_ ? ", autoplay]" : "]");
    const float speed = trackSpeed();
    if (gh2) {
        const uint64_t drawStartNs = SDL_GetTicksNS();
        drawWorld();
        // Two players: the track speed is the mean of their difficulties'
        // (0x826932D0) [C].
        // Development aid: GD02_TRACK=0 hides the track (to look at the band).
        const char* showTrack = SDL_getenv("GD02_TRACK");
        if (!showTrack || *showTrack != '0') {
            track_->draw(canvas_.renderer(), *sceneCache_, *song_, *player_, trackDrawMs(t), speed);
            if (track2_ && player2_) track2_->draw(canvas_.renderer(), *sceneCache_, *song_, *player2_, trackDrawMs(t), speed);
            updateTouchLanes();
        }
        // Development aid: GD02_HUD=0 hides the HUD (to look at the track).
        const char* showHud = SDL_getenv("GD02_HUD");
        std::vector<PerformerState> players{player_->state()};
        if (player2_) players.push_back(player2_->state());
        const PerformerState band = coopBand_ ? coopBand_->state() : PerformerState{};
        if (!showHud || *showHud != '0') hud_->draw(canvas_.renderer(), *sceneCache_, canvas_, players, coopBand_ ? &band : nullptr, t);
        // Development aid: GD02_STATS=1 prints the frame rate and particles.
        if (SDL_getenv("GD02_STATS")) {
            static uint64_t last = 0, work = 0;
            static int frames = 0, particles = 0;
            ++frames;
            const uint64_t now = SDL_GetTicksNS();
            work += now - drawStartNs;
            particles = std::max(particles, track_->particlesDrawn() + (track2_ ? track2_->particlesDrawn() : 0));
            if (!last) last = now;
            if (now - last >= 1'000'000'000ull) {
                SDL_Log("stats: %.1f fps, %.2f ms a frame to draw the track and HUD (CPU), up to %d track particles",
                        double(frames) * 1e9 / double(now - last), double(work) / 1e6 / frames, particles);
                frames = 0, last = now, work = 0, particles = 0;
            }
        }
    } else {
        highway_.draw(canvas_, *song_, *player_, t, speed, title, flashes_);
        char buf[64];
        std::snprintf(buf, sizeof buf, "%d:%02d / %d:%02d", int(std::max(0.0f, t) / 60000), int(std::max(0.0f, t) / 1000) % 60,
                      int(song_->endMs / 60000), int(song_->endMs / 1000) % 60);
        canvas_.text(24, 44, 1.5f, {160, 160, 170, 255}, buf);
    }
    // GH2's HUD shows "SONG FAILED!" itself (HudView).
    if (songLost() && !gh2) canvas_.textCentered(kScreenW * 0.5f, 330, 4, {230, 60, 60, 255}, "SONG FAILED");
    else if (paused_) canvas_.textCentered(kScreenW * 0.5f, 330, 4, {235, 235, 240, 255}, "PAUSED");
    if (captureDebugScreenshot(canvas_, true, t)) running_ = false;
    canvas_.end();
}

// The first screen, shown until there is a disc image. All its drawing is
// here, in one place, for the renderer that replaces the debug canvas.
void App::frameNeedData() {
    if (SDL_getenv("GD02_DIALOG") && !picker_.busy() && dataMessage_.empty()) picker_.open(window_);  // headless tests
    const SDL_Color text{235, 235, 240, 255}, dim{150, 150, 165, 255}, accent{255, 210, 80, 255}, bad{240, 90, 80, 255};
    canvas_.begin({14, 12, 20, 255});
    canvas_.textCentered(kScreenW * 0.5f, 150, 4, text, app::kWindowTitle);
    canvas_.textCentered(kScreenW * 0.5f, 200, 2, dim, std::string(app::kProgram) + " " + app::kVersion +
                                                         ": Guitar Hero II (Xbox 360) reimplementation");
    canvas_.fillRect(190, 280, 900, 150, {40, 34, 60, 255});
#ifdef __ANDROID__
    canvas_.textCentered(kScreenW * 0.5f, 310, 2.5f, accent, "Tap the screen to choose your");
#else
    canvas_.textCentered(kScreenW * 0.5f, 310, 2.5f, accent, "Click or press Enter to choose your");
#endif
    canvas_.textCentered(kScreenW * 0.5f, 345, 2.5f, accent, "Guitar Hero II (Xbox 360) disc image (.iso)");
#ifndef __ANDROID__
    canvas_.textCentered(kScreenW * 0.5f, 390, 2, dim, "or drop it onto this window");
#endif
    canvas_.textCentered(kScreenW * 0.5f, 480, 1.5f, dim, "No game data is included: you need your own copy of the game.");
    canvas_.textCentered(kScreenW * 0.5f, 505, 1.5f, dim, "The game remembers where it is.");
    if (const std::string status = picker_.status(); !status.empty()) canvas_.textCentered(kScreenW * 0.5f, 560, 2, text, status);
    if (!dataMessage_.empty()) canvas_.textCentered(kScreenW * 0.5f, 600, 1.5f, bad, dataMessage_);
    if (captureDebugScreenshot(canvas_, false, 0)) running_ = false;
    canvas_.end();
}

// The debug song list (GD02_DEBUG_MENU=1, or when GH2's menus cannot start).
void App::frameList() {
    canvas_.begin({14, 12, 20, 255});
    canvas_.text(40, 30, 3, {235, 235, 240, 255}, std::string(app::kWindowTitle) + "  " + app::kVersion);
    canvas_.text(40, 70, 1.5f, {150, 150, 165, 255},
                 "Up/Down: song   Left/Right: difficulty   Enter: play   Esc: quit   In a song: 1-5 frets, Enter/Up/Down strum, Tab pause, Esc back");
    canvas_.text(40, 100, 2, {255, 210, 80, 255}, std::string("Difficulty: ") + difficultyName(static_cast<Difficulty>(difficulty_)));
    const int rows = 26;
    const size_t first = cursor_ >= size_t(rows / 2) ? std::min(cursor_ - size_t(rows / 2), songs_.size() > size_t(rows) ? songs_.size() - size_t(rows) : 0) : 0;
    for (size_t i = first; i < songs_.size() && i < first + size_t(rows); ++i) {
        const SongInfo& s = songs_[i];
        const bool sel = i == cursor_;
        if (sel) canvas_.fillRect(36, 136 + float(i - first) * 21 - 3, 1208, 20, {50, 44, 70, 255});
        canvas_.text(44, 136 + float(i - first) * 21, 2, sel ? SDL_Color{255, 255, 255, 255} : SDL_Color{180, 180, 190, 255},
                     s.name + "  -  " + s.artist);
    }
    if (!message_.empty()) canvas_.text(40, 694, 1.5f, {230, 90, 90, 255}, message_);
    if (captureDebugScreenshot(canvas_, false, 0)) running_ = false;
    canvas_.end();
}

}  // namespace

// Enhanced > Graphics / Audio Backend > Restart Now (universal-menus.md
// "Backends"): the App ends and starts again in the same process (in the
// launcher too: the module keeps running and gets the launcher's window
// again), no boot screens, back on Enhanced Options. A walk goes on as
// "<walk>_restarted" (tests/walktest.h).
int runApp(const Options& options) {
    Options o = options;
    for (;;) {
        bool restart = false;
        int r;
        {
            App app(o);
            r = app.run();
            restart = app.restartAsked();
        }
        if (!restart || r != 0) return r;
        SDL_Log("restart: Enhanced Options asked for a restart (the new backends)");
        // In the launcher the launcher starts the game again, as a new Play
        // (its controllers and window handed over again: in the module they
        // were lost, GDUL-028); on its own the game starts again from its start.
        if (const char* h = SDL_getenv("GD_LAUNCHER_HOSTED"); h && h[0] == '1') return 75;  // GD_GAME_EXIT_RESTART
        const std::string walk = o.walk;
        o = options;
        o.song.clear();
        o.startScreen.clear();
        if (!walk.empty()) o.walk = walk + "_restarted", o.startScreen = "enhanced_options_screen";  // a walk checks the backends there
    }
}

std::string startupGraphicsBackend() {
    if (!startupBackends().latched) latchStartupBackends();  // asked before App::run read it
    return startupBackends().graphics;
}

std::string startupAudioBackend() {
    if (!startupBackends().latched) latchStartupBackends();
    return startupBackends().audio;
}
