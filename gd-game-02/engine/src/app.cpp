// SPDX-License-Identifier: LicenseRef-GDE-PolyForm-NC-1.0.0-plus-terms
// Guitar Dream Engine, https://github.com/mbracali/prj-gd-engine. See LICENSE and LICENSE-ADDITIONAL-TERMS.md.
// Modified by YOUR NAME on 2026-11-01: online face-off: lobby, network pump, remote player in the song loop, online hooks in input and drawing.
#include "app.h"

#include <SDL3/SDL.h>

#include <algorithm>
#include <bit>
#include <cmath>
#include <cstdio>
#include <deque>
#include <filesystem>
#include <fstream>
#include <functional>
#include <map>
#include <memory>
#include <mutex>
#include <optional>
#include <set>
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
#include "net/lobby_preview.h"
#include "net/net_socket.h"
#include "net/coop_sim.h"
#include "net/lobby_text.h"
#include "net/online.h"
#include "net/online_lobby.h"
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
#include "scene/ui_styles.h"
#include "script/script.h"
#include "tests/walktest.h"
#include "ui/career.h"
#include "ui/enhanced_panel.h"
#include "ui/natives.h"
#include "ui/port_draw.h"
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
// Online co-op: how long a press of the Star Power button waits for the partner's (Player::setStarPowerWindow).
constexpr float kCoopStarPowerWindowMs = 5000.0f;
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
    void openOnline() override { pendingOnline_ = true; }  // the main menu's ONLINE: taken up at the start of the next frame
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

    // ---- online face-off (docs/online.md; added by the online mod)
    // `--online`: the lobby (net/online_lobby.h) replaces the debug song list;
    // the song is then played without GH2's menus (like --song), as a face-off
    // between this machine's player and a Player fed by the other machine's
    // inputs.
    void onlineFrame();
    void drawLobby();  // the lobby in GH2's look (PortDraw), or the debug canvas for what is not ported yet
    void onlinePump();
    void onlineAction(const InputEvent& a);
    bool onlineText(const SDL_Event& e);
    void onlineHost();
    void onlineJoin();
    void onlineLeave(const std::string& message);
    bool onlineLoad(size_t index, int difficulty, int mode);
    // The setlist (docs/online.md): the host keeps it, the guest asks him to change it.
    std::string setlistCheck(bool add, uint8_t owner, const std::string& song) const;
    void setlistApply(uint8_t owner, const online::SetlistReq& rq);  // host only
    void setlistLocal(bool add);                                     // this player's key: add the marked song / take off his last
    void onlineStartFromLobby();                                     // host: the setlist's first song, else the marked one
    void onlineCheckReady();
    void onlineSongPump();  // the song's part of the pump: ready, start, the other's inputs, the end (lobby and career co-op)
    void gameBeginNow();
    bool mirrorBeginAsked_ = false;  // career co-op: the script asked to begin; the song waits for the Start
    void onlineSongEnded();
    void onlineResult();
    void netInput(online::Input::Kind kind, float t, float value);
    void netWhammy(float value, float t);
    void feedNetBot(float t);
    void updateRemote(float t);
    void applyRemote(Player& r, const online::Input& in);
    Player* localPlayer() { return localSlot_ == 0 ? player_.get() : player2_.get(); }
    Player* remotePlayer() { return localSlot_ == 0 ? player2_.get() : player_.get(); }
    uint32_t chartHash() const;
    std::string lastIpFile() const;
    std::string onlinePrefsFile() const;
    void onlineSetupLobby();  // the characters to pick from and the saved settings
    void onlineSavePrefs() const;
    void onlineDefaultOutfit(bool host);
    bool onlineOutfitSaved_ = false;  // the character in the lobby came from the saved settings
    bool onlineMode_ = false;   // --online: the lobby is the front end
    // The main menu's ONLINE (orange fret): the GH2 menus are taken down, the lobby is the front end until it is left,
    // then the menus come back (enterOnlineFromMenu, leaveOnlineToMenu).
    bool pendingOnline_ = false, menuOnline_ = false;
    void enterOnlineFromMenu();
    void leaveOnlineToMenu();
    // The career co-op (docs/online.md): both machines run GH2's own menus, mirrored. The host orders every menu press
    // (its own as player 0, the guest's as player 1), applies them and logs them; the guest applies the log, each event
    // on the screen it was made on. The host's career is the guest's, in memory; only the host saves.
    bool mirror_ = false, mirrorHost_ = false;
    uint32_t mirrorSeed_ = 0, mirrorSeq_ = 0;
    int mirrorSlot_ = -1;
    std::string mirrorCareer_;                 // the guest's copy of the host's career, as it arrived
    std::deque<online::MenuEvent> mirrorQ_;    // host: presses waiting for a still screen; guest: the log waiting for its screen
    uint64_t mirrorWaitNs_ = 0, mirrorSyncNs_ = 0, mirrorNoteUntilMs_ = 0, mirrorCareerNs_ = 0;
    uint32_t mirrorCareerHash_ = 0;  // host: the career as last sent to the guest
    std::string mirrorNote_;
    void careerPickOpen();
    void careerCoopStart(int slot);            // host: the band is picked
    // The career co-op's menus are live (mirrored) when no song is loaded, and also once the song is over: GH2 keeps the
    // song's players alive under the result screens (the newspaper, the bass reward, New Song / Replay / Exit).
    bool mirrorMenusLive() const { return !player_ || wonSent_ || lostSent_; }
    void mirrorBegin(uint32_t seed, int slot, bool host);
    void mirrorEnd(const std::string& why);
    void mirrorPump();
    void mirrorLocalInput(const InputEvent& a);
    void mirrorApply(const online::MenuEvent& e);
    uint32_t mirrorHash();
    void drawMirrorNote();
    bool netPlay_ = false;      // the loaded song is an online face-off
    bool onlineAutoDone_ = false;
    int localSlot_ = 0;         // 0: the host's player (left track), 1: the guest's
    online::Session net_;
    OnlineLobby lobby_;
    LobbyPreview* lobbyPreview();
    std::optional<online::Ready> peerReady_;
    uint32_t myHash_ = 0;
    bool settingsApplied_ = false, starting_ = false, onlineAborted_ = false;
    uint64_t startAtNs_ = 0;
    std::deque<online::Input> remoteQ_;
    float remoteClock_ = -1e9f;
    int lateInputs_ = 0;
    float lastWhammySent_ = 0;
    uint64_t lastWhammyNs_ = 0;
    std::optional<online::Result> remoteEnd_;
    online::Result localFinal_, remoteSim_;
    bool resultPending_ = false;
    uint64_t resultAtNs_ = 0;
    std::string previewSong_, lobbyPreviewWant_;  // the lobby's song preview: playing, and the marked one waiting its turn
    uint64_t previewWantMs_ = 0;
    void onlinePreviewMusic();
    uint64_t resultShownMs_ = 0;  // when the result screen came up (the next song of the setlist starts a while after)
    std::string onlineSong_;  // --song with --online: the lobby's first pick
    DevMode netMode_ = DevMode::FaceOff;  // the loaded online song: face-off, pro face-off or co-op
    // Online co-op (docs/online.md): the band's state depends on the order of both players' events, so both
    // machines simulate both players on one fixed grid of song time, `coopDelay_` behind the song clock, from the
    // two input queues in (time, slot) order (net/coop_sim.h).
    bool netCoop_ = false;
    bool coopOnline() const { return netPlay_ && netCoop_; }
    std::unique_ptr<CoopSim> coopSim_;  // net/coop_sim.h: only in an online co-op song
    // The local player's "feel": a copy of the local player judged at once, with no band, used only for what this player
    // sees and hears of his own playing (his highway, the flames, the miss sound, the guitar track), so the co-op's delay
    // (the band is simulated behind the song clock) is not felt. The band, the HUD, the Star Power and the other player
    // come from the shared simulation.
    std::unique_ptr<Player> feel_;
    Player& viewPlayer(int slot) { return feel_ && coopOnline() && slot == localSlot_ ? *feel_ : slot == 0 ? *player_ : *player2_; }
    float coopDelay_ = 0;
    float coopRemoteWm_ = -5000.0f;  // the other machine's clock watermark: its inputs up to here have all arrived
    float coopSentWm_ = -1e9f;
    int coopFinalStars_ = 0;
    bool coopFinalFailed_ = false;
    bool onlineMissSound_ = true;         // the miss sound of this player's own mistakes (the lobby's setting)
    bool onlineHyper_ = false;            // hyperspeed on this machine's screen (the lobby's setting)
    std::map<std::string, std::string> outfitCharacter_;  // outfit -> character (gh2.dta), for the grim's scythe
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
    std::unique_ptr<LobbyPreview> lobbyPreview_;  // the lobby's 3D guitarists (made when first drawn); after data_, which it reads
    // The lobby's GH2 menu font (the menus, and their ScreenText, are down while it is up); GPU objects: reset before the canvas.
    std::unique_ptr<scene::MiloLibrary> lobbyMilos_;
    std::unique_ptr<gfx::SceneCache> lobbyCache_;
    std::unique_ptr<ui::ScreenText> lobbyFont_;
    bool lobbyFontFailed_ = false;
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
    // Online test aid (--autoplay, GD02_AUTOPLAY=1 or Enhanced > Autoplay): the local player is played by a bot, whose
    // presses go to the other machine like a controller's (feedNetBot).
    std::unique_ptr<Autoplay> netBot_;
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
    std::array<int, 2> bandPart_{0, 1};  // the co-op part each slot picked in the lobby: 0 guitar, 1 bass / rhythm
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
    if (options_.online) {
        // The online lobby is the front end (no GH2 menus): a song given with
        // --song is only the lobby's first choice.
        onlineMode_ = true;
        debugMenu_ = true;
        onlineSong_ = options_.song;
        options_.song.clear();
        std::string netError;
        net::init(netError);
    }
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
    if ((!options_.song.empty() || onlineMode_) && options_.walk.empty()) loadEnhanced();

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
        if (pendingOnline_) enterOnlineFromMenu();
        if (onlineMode_) onlinePump();
        if (mirror_) mirrorPump();
        if (ui_) frameUi();
        else if (player_ && (begun_ || !onlineMode_)) frameSong();
        else if (!data_) frameNeedData();
        else if (onlineMode_) onlineFrame();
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
    net_.close();
    netPlay_ = false;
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
    lobbyPreview_.reset();  // its GPU objects go before the canvas does
    lobbyFont_.reset(), lobbyCache_.reset(), lobbyMilos_.reset();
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
    if (mirror_) {
        // The career co-op: the host's seed (both machines draw the same), no auto-repeat, the band's career.
        ui_->reseed(mirrorSeed_);
        ui_->setMirror(true);
        ui::Session& s = ui_->session();
        s.careerCoop = true, s.mirrorGuest = !mirrorHost_, s.profileSlot = mirrorSlot_;
        // The menus start past the boot (which loads the save): the host's career is read from its file here (a save of
        // an empty career over it would lose everything), the guest's is the host's copy.
        if (mirrorHost_) {
            int code = 0;
            if (!ui_->loadSave(code)) SDL_Log("career co-op: the host's career could not be loaded (%d)", code);
        } else if (!ui_->career().fromText(mirrorCareer_)) {
            SDL_Log("career co-op: the host's career could not be read");
        }
    }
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
    // Past the boot splashes (which load the save) the career must be read here: back from the online lobby the menus start
    // on the main menu, and a later save of an empty career would replace the player's own.
    if ((skip || skipBootIntro_) && !walk_ && !mirror_) {
        int code = 0;
        ui_->loadSave(code);
    }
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
            // Online: a face-off on one difficulty, no bots; the lobby has set localSlot_.
            if (netPlay_) {
                mode_ = netMode_;  // face-off, pro face-off (both play every note) or co-op
                difficulties_ = {difficulty_, difficulty_};
                parts_ = {"guitar", "guitar"};
                if (mode_ == DevMode::Coop) {
                    // Each player picked his part in the lobby (by slot: the host's is 0): the guitar (the lead) or the
                    // second instrument the song has (bass, else rhythm). Both may pick the same one.
                    const SongAudio& a = info.coopAudio ? *info.coopAudio : info.audio;
                    const std::string second = a.tracks.count("bass") ? "bass" : a.tracks.count("rhythm") ? "rhythm" : "guitar";
                    for (size_t s = 0; s < 2; ++s) parts_[s] = bandPart_[s] == 1 ? second : "guitar";
                }
            }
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
        // Online: always the normal song speed (the slowed or sped-up song is each machine's own setting; both must judge the same).
        songSpeed_ = mode_ == DevMode::Practice || netPlay_ ? 1.0 : gd::core::speed::songSpeed(enhancedValue("song_speed"));
        trackFactor_ = float(gd::core::speed::trackSpeedFactor(enhancedValue("track_speed")));
        playRules_ = rules_;
        playRules_.slopMs = gd::core::speed::slopMs(rules_.slopMs, songSpeed_);
        if (!gd::core::speed::isNormalSpeed(songSpeed_) || trackFactor_ != 1.0f)
            SDL_Log("song speed %.0f %%, track speed x%.2f, hit window %.0f ms", songSpeed_ * 100, double(trackFactor_), double(playRules_.slopMs));
        player_ = std::make_unique<Player>(*song_, part0, static_cast<Difficulty>(difficulties_[0]), playRules_,
                                           netPlay_ ? (localSlot_ == 0 ? input_.lastMode() : ControllerMode::Guitar)
                                                    : two ? modeOfPad(pads_[0]) : input_.lastMode(),
                                           noFail, faceOff ? 0 : -1, config);
        player_->setCalibrationMs(calibrationMs());
        player_->setBigNotes(song_->bigNotes[size_t(part0)]);
        if (part0 == Part::Bass) player_->setBassRanges(song_->bassRanges);
        player_->setForgivingHopos(enhancedValue("hopo_mode") == "forgiving");
        player_->setEasyChords(enhancedValue("easy_chords") == "on");
        bot_ = autoplay ? std::make_unique<Autoplay>(player_->chart(), faceOff ? 0 : -1) : nullptr;
        player2_.reset(), bot2_.reset(), coopBand_.reset(), feel_.reset();
        sharedMeter_ = {};
        guitarHeard_ = true;
        activeGem_ = 0, activePlayers_ = 0;
        if (two) {
            player2_ = std::make_unique<Player>(*song_, part1, static_cast<Difficulty>(difficulties_[1]), playRules_, netPlay_ ? (localSlot_ == 1 ? input_.lastMode() : ControllerMode::Guitar)
                                                         : autoplay || !ui_ ? ControllerMode::Guitar : modeOfPad(pads_[1]),
                                                true, faceOff ? 1 : -1, config);
            player2_->setNumber(1);
            player2_->setCalibrationMs(calibrationMs());
            player2_->setBigNotes(song_->bigNotes[size_t(part1)]);
            if (part1 == Part::Bass) player2_->setBassRanges(song_->bassRanges);
            player2_->setForgivingHopos(enhancedValue("hopo_mode") == "forgiving");
            player2_->setEasyChords(enhancedValue("easy_chords") == "on");
            // Without the menus the second player always autoplays.
            if ((autoplay || !ui_) && !netPlay_) bot2_ = std::make_unique<Autoplay>(player2_->chart(), faceOff ? 1 : -1);
            normaliseScores(*player_, *player2_);
            if (coop) {
                // The band (0x822C9E80): its crowd at the harder difficulty,
                // the easier player's targets mapped onto it; one meter.
                coopBand_ = std::make_unique<BandPerformer>(*song_, rules_, static_cast<Difficulty>(difficulties_[0]),
                                                            static_cast<Difficulty>(difficulties_[1]), info.id);
                linkCoop(*player_, *player2_, *coopBand_, sharedMeter_);
                if (netPlay_) player_->setStarPowerWindow(kCoopStarPowerWindowMs), player2_->setStarPowerWindow(kCoopStarPowerWindowMs);
                if (netPlay_) {
                    const Part lp = localSlot_ == 0 ? part0 : part1;
                    feel_ = std::make_unique<Player>(*song_, lp, static_cast<Difficulty>(difficulties_[size_t(localSlot_)]), playRules_, input_.lastMode(), true, -1, config);
                    feel_->setNumber(localSlot_);
                    feel_->setCalibrationMs(calibrationMs());
                    feel_->setBigNotes(song_->bigNotes[size_t(lp)]);
                    feel_->setForgivingHopos(enhancedValue("hopo_mode") == "forgiving");
                }
            }
        }
        // Online test aid: a bot plays the local player (the faceoff's own sections, else every gem).
        netBot_.reset();
        if (netPlay_ && (options_.autoplay || envOn("GD02_AUTOPLAY") || enhancedValue("autoplay") == "on")) {
            netBot_ = std::make_unique<Autoplay>(localPlayer()->chart(), faceOff ? localSlot_ : -1);
            SDL_Log("online: autoplay on, a bot plays this machine's player");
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
        player_.reset(), bot_.reset(), netBot_.reset(), song_.reset(), pendingStream_.reset();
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
        track_->setLefty(netPlay_ ? (localSlot_ == 0 && input_.lefty(0)) : input_.lefty(0));
        if (track2_) track2_->reset(extendAtMs_), track2_->setLefty(netPlay_ ? (localSlot_ == 1 && input_.lefty(0)) : input_.lefty(1));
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
    if (netPlay_) onlineSongEnded();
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
    coopSim_.reset(), feel_.reset();
    bot_.reset(), netBot_.reset(), player_.reset(), bot2_.reset(), player2_.reset(), coopBand_.reset(), song_.reset(), pendingStream_.reset();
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
    if (onlineMode_ && !player_ && onlineText(e)) {
        actions_.clear();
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
    return ui_ && !mirror_ && !ui_->inSplashes() && !input_.inGame();  // the career co-op's mirrored menus take no mouse / touch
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
        // The career co-op's menus: a press goes to the host's order, not to the screen (Back on the main menu leaves).
        if (mirror_ && mirrorMenusLive()) {
            if (a.down && a.action == Action::Back && ui_->currentScreen() == "main_screen") mirrorEnd("");
            else mirrorLocalInput(a);
            return;
        }
        if (mirror_ && a.down) SDL_Log("mirror: press NOT mirrored (a song object is alive) action %d on '%s'", int(a.action), ui_->currentScreen().c_str());
        // gd01's: Escape (Back) three times in a row on the main menu quits.
        if (a.down) escapes_ = a.action == Action::Back && ui_->currentScreen() == "main_screen" ? escapes_ + 1 : 0;
        if (escapes_ >= 3) {
            running_ = false;
            return;
        }
        if (player_ && begun_ && !paused_) playerAction(a);
        // The career co-op's song: no pause and no leaving (the other player cannot wait); a closed window ends it.
        if (mirror_ && player_ && netPlay_ && (a.action == Action::Start || a.action == Action::Back)) return;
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
    if (player_ && netPlay_) {
        // Online: no pause (the other player cannot wait); Back leaves the song.
        if (a.action == Action::Back && a.down) {
            net_.sendAbort("O outro jogador saiu da música");
            onlineAborted_ = true;
            endSong();
        } else if (a.action != Action::Start) {
            playerAction(a);
        }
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
    if (onlineMode_) {
        onlineAction(a);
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
    if (netPlay_) return localPlayer();  // online: every local device plays the local player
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
    if (coopOnline()) {
        // Online co-op: nothing is judged here; the input goes to the other machine and waits in the local
        // queue, to be judged with the other player's at the same song time (updateCoopSim).
        // The feel copy takes them at once (everything but the Star Power, which is the band's).
        if (feel_) feel_->update(t);
        if (isFret(a.action)) {
            if (feel_) a.down ? feel_->fretDown(fretOf(a.action), t) : feel_->fretUp(fretOf(a.action), t);
            netInput(a.down ? online::Input::Kind::FretDown : online::Input::Kind::FretUp, t, float(fretOf(a.action)));
        } else if (a.action == Action::Strum && a.down) {
            if (feel_) feel_->strum(t);
            netInput(online::Input::Kind::Strum, t, 0);
        } else if (a.action == Action::StarPower) {
            netInput(online::Input::Kind::StarPower, t, a.down ? 1.0f : 0.0f);
        } else if (a.action == Action::Whammy && !a.analog) {
            if (feel_) feel_->setWhammy(a.down);
            netInput(online::Input::Kind::WhammyKey, t, a.down ? 1.0f : 0.0f);
        }
        return;
    }
    p->update(t);
    if (isFret(a.action)) {
        if (a.down) p->fretDown(fretOf(a.action), t);
        else p->fretUp(fretOf(a.action), t);
        netInput(a.down ? online::Input::Kind::FretDown : online::Input::Kind::FretUp, t, float(fretOf(a.action)));
    } else if (a.action == Action::Strum && a.down) {
        p->strum(t);
        netInput(online::Input::Kind::Strum, t, 0);
    } else if (a.action == Action::StarPower) {
        p->starPowerEngage(a.down, t);  // Select / tilt (force_mercury): engaged while held
        netInput(online::Input::Kind::StarPower, t, a.down ? 1.0f : 0.0f);
    } else if (a.action == Action::Whammy && !a.analog) {
        p->setWhammy(a.down);  // a key or button; an analog bar is sampled every frame
        netInput(online::Input::Kind::WhammyKey, t, a.down ? 1.0f : 0.0f);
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
            if (netPlay_ && p != localSlot_) continue;  // the other machine syncs its own
            for (int f = 0; f < 5; ++f)
                if (heldBeforeLive_[size_t(p)] & (1u << f)) {
                    if (!coopOnline()) pl->fretDown(f, t);
                    else if (feel_) feel_->fretDown(f, t);
                    netInput(online::Input::Kind::FretDown, t, float(f));
                }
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
        // Online: the miss sound is the local player's alone (the other one's mistakes are heard from the
        // music, not as a second sound), and the lobby's setting can switch it off.
        if (matcher && netPlay_ && (player != localSlot_ || !onlineMissSound_)) continue;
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
    feedNetBot(t);  // before the co-op watermark below: its presses are stamped up to this frame's time
    // The analog whammy bar, sampled every frame (Player's movement detection).
    if (!paused_) {
        if (netPlay_) {
            if (controllersLive_ && input_.analogWhammy()) {
                if (!coopOnline()) localPlayer()->setWhammyValue(input_.whammyValue(), t);
                else if (feel_) feel_->setWhammyValue(input_.whammyValue(), t);
                netWhammy(input_.whammyValue(), t);
            }
        } else if (!player2_) {
            if (!bot_ && input_.analogWhammy()) player_->setWhammyValue(input_.whammyValue(), t);
        } else {
            for (int p = 0; p < 2; ++p) {
                Player& pl = p == 0 ? *player_ : *player2_;
                if (!botFor(&pl) && input_.analogWhammy(pads_[size_t(p)])) pl.setWhammyValue(input_.whammyValue(pads_[size_t(p)]), t);
            }
        }
    }
    const bool over = exploded_ || wonSent_ || lostSent_;
    if (coopOnline() && coopSim_ && coopDelay_ > 0 && !paused_) {
        // Lockstep: only up to what both machines have all the inputs of. The other's watermark says so; if it has
        // not moved for two seconds (a dead wire) the simulation goes on without it and counts the late inputs.
        float upTo = t - coopDelay_;
        if (coopRemoteWm_ < upTo && upTo - coopRemoteWm_ < 2000.0f) upTo = coopRemoteWm_;
        coopSim_->advance(upTo);
        lateInputs_ = coopSim_->lateInputs();
        if (t - coopSentWm_ >= 16.0f) net_.sendClock(t - 1.0f), coopSentWm_ = t;  // later inputs are stamped after it
    }  // keeps going after the end, up to the song's last moment
    if (feel_ && coopOnline() && !over && !paused_) feel_->update(t);
    if (feel_ && coopOnline() && player_ && player2_) {
        // Star Power is the band's: the local highway's copy has no partner or shared meter, so it takes the state
        // of this slot's player in the simulation (else only the other player's highway showed the effect).
        const Player& real = localSlot_ == 0 ? *player_ : *player2_;
        feel_->mirrorStarPower(real.starPowerActive(), real.starPowerReady(), real.starMeter());
    }
    if (!over && !paused_) {
        if (coopOnline()) {
            // judged by updateCoopSim above
        } else if (netPlay_) {
            // Online: the local player at the song clock, the remote one a
            // little behind it, from the inputs the other machine sent.
            localPlayer()->update(t);
            updateRemote(t);
        } else {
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
    // Online co-op: the local player's own playing comes from the feel copy (judged at once), the rest from the simulation.
    const bool feelOn = feel_ && coopOnline();
    const std::vector<PlayerEvent> feelEvents = feelOn ? feel_->takeEvents() : std::vector<PlayerEvent>{};
    auto evFor = [&](int slot) -> const std::vector<PlayerEvent>& { return feelOn && slot == localSlot_ ? feelEvents : slot == 0 ? events : events2; };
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
        track_->onEvents(evFor(0), viewPlayer(0), t);
        hud_->onEvents(events, 0, t);
        if (track2_ && player2_) track2_->onEvents(evFor(1), viewPlayer(1), t), hud_->onEvents(events2, 1, t);
        if (coopBand_) hud_->onEvents(bandEvents, -1, t);
    }
    if (feelOn) {
        // The local player's miss sound is his own playing's (at once); his Star Power and phrase sounds are the band's.
        for (int slot = 0; slot < 2; ++slot) {
            const std::vector<PlayerEvent>& band = slot == 0 ? events : events2;
            if (slot != localSlot_) {
                gameSounds(slot, band);
                continue;
            }
            std::vector<PlayerEvent> misses, others;
            for (const PlayerEvent& e : feelEvents)
                if (e.kind == PlayerEvent::Kind::Miss) misses.push_back(e);
            for (const PlayerEvent& e : band)
                if (e.kind != PlayerEvent::Kind::Miss) others.push_back(e);
            gameSounds(slot, misses);
            gameSounds(slot, others);
        }
    } else {
        gameSounds(0, events);
        if (player2_) gameSounds(1, events2);
    }
    // The whammy's bend: each player's slip voice, back to speed 1 once it
    // lags 0.9 x max_slip (270 ms); every hit jumps it back in sync.
    for (int k = 0; k < (player2_ && parts_[0] != parts_[1] ? 2 : 1); ++k) {
        const Player* pl = &viewPlayer(k);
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
        mixer_.setGuitarAudible(viewPlayer(0).guitarAudible());
        mixer_.setGuitar2Audible(viewPlayer(1).guitarAudible());
    } else {
        // One part for both: the latest hit or miss of either [I].
        // Online: only this player's own hits and misses move the guitar (not the other player's).
        const std::vector<PlayerEvent>* both[2] = {&evFor(0), &evFor(1)};
        const int from = netPlay_ ? localSlot_ : 0, to = netPlay_ ? localSlot_ + 1 : 2;
        for (int who = from; who < to; ++who)
            for (const PlayerEvent& e : *both[who]) {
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
        if (coopOnline()) net_.sendClock(1e9f);  // no more input from this machine: the other's simulation may finish
    }
    if (!wonSent_ && !lostSent_ && songLost()) {
        lostSent_ = true, overNs_ = now, overT_ = t, outroAtNs_ = now + uint64_t(kLoseOutroMs * 1e6);
        if (band_) band_->setResult(false);
        ui_->gameEvent("game_lost");
        if (encoreCheck_) ui_->gameEvent("encore_lost");
        ui_->gameEvent("game_over");
        if (coopOnline()) net_.sendClock(1e9f);
    }
    // Online co-op: the result screens read the band's simulation, which runs a little behind: wait (up to 4 s) for its end.
    const bool simBehind = coopOnline() && coopSim_ && !coopSim_->finished() && now < outroAtNs_ + 4'000'000'000ull;
    if ((wonSent_ || lostSent_) && !outroSent_ && !paused_ && !simBehind && now >= outroAtNs_) {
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
    // Online co-op waits (up to 4 s) for the band's simulation to reach the end: its score is the result.
    const bool coopBehind = coopOnline() && coopSim_ && !coopSim_->finished() && t < song_->endMs + outro + 4000.0f;
    if (!paused_ && mode_ != DevMode::Practice && !coopBehind && (t > song_->endMs + outro || (songLost() && t > failMs_ + 3000))) endSong();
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
    drawMirrorNote();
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
    // The career co-op: this co-op song is played online (the other machine plays player 2 / 1), by the menus' own setup.
    const bool mirrorSong = mirror_ && mode_ == DevMode::Coop;
    if (mirrorSong) {
        netPlay_ = true, netMode_ = DevMode::Coop, netCoop_ = true;
        localSlot_ = mirrorHost_ ? 0 : 1;
        coopSim_.reset();
        coopDelay_ = 0;
        onlineHyper_ = false, onlineMissSound_ = true;
        peerReady_.reset(), remoteEnd_.reset();
        remoteQ_.clear();
        remoteClock_ = -1e9f;
        coopRemoteWm_ = -5000.0f, coopSentWm_ = -1e9f;
        net_.resetRemoteClock();
        lateInputs_ = 0;
        lastWhammySent_ = 0;
        settingsApplied_ = starting_ = onlineAborted_ = resultPending_ = mirrorBeginAsked_ = false;
    }
    if (mirror_ && !mirrorHost_ && ui_) ui_->session().guitarAwards.clear();  // the guest's rewards are the host's, per song (mirrorPump)
    if (!loadSong(*it, setup.difficulty, autoplay && !mirrorSong, setup.bandVolume, setup.guitarVolume, setup.fastIntro)) {
        netPlay_ = netCoop_ = false;
        if (mirrorSong) {
            online::Ready bad;
            bad.ok = false;
            bad.note = message_.empty() ? "não foi possível carregar a música" : message_;
            net_.sendReady(bad);
        }
        error = message_;
        return false;
    }
    if (mirrorSong) {
        if (player_ && player2_ && coopBand_) coopSim_ = std::make_unique<CoopSim>(*player_, *player2_, *coopBand_, song_->endMs, localSlot_);
        myHash_ = chartHash();
    }
    if (track_) track_->setLefty(setup.lefty || setup.leftys[0]);
    if (track2_) track2_->setLefty(setup.leftys[1]);
    overNs_ = 0;
    return true;
}

void App::gameBegin() {
    if (netPlay_ && mirror_) {
        // The career co-op: the song starts when both machines are ready, at the time the host sets (onlineSongPump).
        if (mirrorBeginAsked_) return;
        mirrorBeginAsked_ = true;
        online::Ready me;
        me.hash = myHash_;
        me.controller = input_.lastMode() == ControllerMode::Joypad ? 1 : 0;
        me.forgiving = enhancedValue("hopo_mode") == "forgiving";
        me.calibrationMs = calibrationMs();
        net_.sendReady(me);
        return;
    }
    gameBeginNow();
}

void App::gameBeginNow() {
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
    if ((ui_ && ui_->cheatOn("cheat_hyper_speed_mode")) || (netPlay_ && onlineHyper_)) speed *= 1.5f;  // online: the lobby's setting
    if (track_ && !debugHighway_) {
        // Audio / Video Calibration: the highway follows the heard delay and
        // is drawn ahead by the video delay (trackDrawMs).
        const float drawT = trackDrawMs(lastT_);
        track_->draw(canvas_.renderer(), *sceneCache_, *song_, viewPlayer(0), drawT, speed);
        if (track2_ && player2_) track2_->draw(canvas_.renderer(), *sceneCache_, *song_, viewPlayer(1), drawT, speed);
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
    // Online: this player's Hyperspeed setting (the cheat's x1.5, on this screen only).
    const float speed = trackSpeed() * (netPlay_ && onlineHyper_ ? 1.5f : 1.0f);
    if (gh2) {
        const uint64_t drawStartNs = SDL_GetTicksNS();
        drawWorld();
        // Two players: the track speed is the mean of their difficulties'
        // (0x826932D0) [C].
        // Development aid: GD02_TRACK=0 hides the track (to look at the band).
        const char* showTrack = SDL_getenv("GD02_TRACK");
        if (!showTrack || *showTrack != '0') {
            track_->draw(canvas_.renderer(), *sceneCache_, *song_, viewPlayer(0), trackDrawMs(t), speed);
            if (track2_ && player2_) track2_->draw(canvas_.renderer(), *sceneCache_, *song_, viewPlayer(1), trackDrawMs(t), speed);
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
    if (netPlay_) {
        char buf[96];
        std::snprintf(buf, sizeof buf, "online: ping %.0f ms, %s %.0f ms atrás%s", net_.rttMs(), coopOnline() ? "banda" : "adversário",
                      double(coopOnline() ? coopDelay_ : net_.delayMs()), lateInputs_ ? ", alguns inputs atrasados" : "");
        lobbyText(canvas_, 24, 8, 1.2f, {150, 150, 165, 255}, buf);
    }
    if (coopOnline() && coopSim_ && player_ && player2_ && !paused_ && !songLost()) {
        // Co-op's Star Power needs both players to press the button, the second within kCoopStarPowerWindowMs of the
        // first (Player::starPowerEngage): say who is waiting for whom, and for how long.
        const Player& me = localSlot_ == 0 ? *player_ : *player2_;
        const Player& other = localSlot_ == 0 ? *player2_ : *player_;
        const float now = coopSim_->gridMs();
        std::string msg;
        if (me.starPowerReady() && !me.starPowerActive()) {
            const float theirs = other.starPowerWantUntil() - now, mine = me.starPowerWantUntil() - now;
            const bool theyHold = other.starPowerEngaged(), iHold = me.starPowerEngaged();
            auto secs = [](float ms) { return std::to_string(std::max(1, int(std::ceil(ms / 1000.0f)))); };
            if ((theyHold || theirs > 0) && !iHold)
                msg = theyHold ? "O parceiro quer ativar o Star Power: aperte o seu também!" : "O parceiro quer ativar o Star Power: aperte em até " + secs(theirs) + " s!";
            else if (iHold || mine > 0)
                msg = iHold ? "Aguardando o parceiro ativar o Star Power..." : "Aguardando o parceiro ativar o Star Power (" + secs(mine) + " s)...";
        }
        if (!msg.empty()) {
            const float w = float(lobbytext::layout(msg).glyphs) * 8.0f * 2.0f;
            const float x = kScreenW * 0.5f - w * 0.5f;
            canvas_.fillRect(x - 14, 128, w + 28, 34, {10, 10, 20, 200});
            lobbyText(canvas_, x, 136, 2.0f, {255, 210, 80, 255}, msg);
        }
    }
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

// ---- Online face-off (docs/online.md). Added by the online mod.
//
// One TCP connection, inputs only: each machine judges its own player at once
// and sends every input (stamped with its song clock); the other machine plays
// them on the remote player, `delayMs()` behind its own clock, so the inputs
// have arrived by the time they are judged. Both machines run the same rules
// on the same chart and inputs, so they agree on the scores.

std::string App::lastIpFile() const {
    const std::string dir = prefDir();
    return dir.empty() ? std::string() : dir + "online_ip.txt";
}

std::string App::onlinePrefsFile() const {
    const std::string dir = prefDir();
    return dir.empty() ? std::string() : dir + "online_prefs.txt";
}

// What the lobby offers, and the settings kept from last time. Every outfit
// of config/gen/gh2.dtb is offered, the bonus and the ones the store sells
// too (the choice is only how a guitarist looks on stage, not a prize); the
// first entry, "", is the song's own look. Every guitar of config/gen/guitars.dtb
// with its skins is offered the same way: the guitars of type "guitar" for
// anyone, and the grim (as ui/char_select.cpp's guitars()) the scythe only.
// Both players start on different characters (main.dta's
// reset_player_settings: punk1 and rockabill1).
void App::onlineSetupLobby() {
    lobby_.outfits.assign(1, std::string());
    lobby_.guitars.assign(1, {});
    lobby_.grimGuitars.assign(1, {});
    lobby_.grimOutfits.clear();
    outfitCharacter_.clear();
    try {
        const DataNode gh2 = scene::loadPlainDta(*data_, "config/gen/gh2.dtb");
        if (const DataNode* cs = gh2.find("characters"))
            for (size_t k = 1; k < cs->children.size(); ++k) {
                const DataNode& c = cs->children[k];
                if (!c.isList() || c.children.empty() || !c.children[0].isText()) continue;
                const std::string character = c.children[0].s;
                for (size_t i = 1; i < c.children.size(); ++i) {
                    const DataNode& o = c.children[i];
                    if (!o.isList() || o.children.empty() || !o.children[0].isText()) continue;
                    outfitCharacter_[o.children[0].s] = character;
                    lobby_.outfits.push_back(o.children[0].s);
                    if (character == "grim") lobby_.grimOutfits.push_back(o.children[0].s);
                }
            }
    } catch (const std::exception& e) {
        SDL_Log("online: the characters could not be read: %s", e.what());
    }
    try {
        const DataNode gs = scene::loadPlainDta(*data_, "config/gen/guitars.dtb");
        for (const DataNode& g : gs.children) {
            if (!g.isList() || g.children.empty() || !g.children[0].isText()) continue;
            OnlineLobby::GuitarOpt opt;
            opt.name = g.children[0].s;
            std::string type;
            if (const DataNode* t = g.find("type")) type = t->textAt(1);
            if (const DataNode* skins = g.find("skins"))
                for (size_t k = 1; k < skins->children.size(); ++k) {
                    const DataNode& sk = skins->children[k];
                    if (sk.isList() && !sk.children.empty() && sk.children[0].isText()) opt.skins.push_back(sk.children[0].s);
                }
            if (type == "guitar") lobby_.guitars.push_back(opt);
            else if (type == "grim") lobby_.grimGuitars.push_back(opt);
        }
    } catch (const std::exception& e) {
        SDL_Log("online: the guitars could not be read: %s", e.what());
    }
    std::string outfit, guitarPick, skinPick;
    bool haveOutfit = false;
    if (const std::string f = onlinePrefsFile(); !f.empty()) {
        std::ifstream in(f);
        std::string line;
        while (std::getline(in, line)) {
            while (!line.empty() && (line.back() == '\r' || line.back() == ' ')) line.pop_back();
            const size_t eq = line.find('=');
            if (eq == std::string::npos) continue;
            const std::string key = line.substr(0, eq), value = line.substr(eq + 1);
            if (key == "mode") lobby_.mode = value == "2" ? 2 : value == "1" ? 1 : 0;
            else if (key == "hyper") lobby_.hyper = value == "1";
            else if (key == "misssound") lobby_.missSound = value != "0";
            else if (key == "outfit") outfit = value, haveOutfit = true;
            else if (key == "guitar") guitarPick = value;
            else if (key == "skin") skinPick = value;
        }
    }
    const auto it = std::find(lobby_.outfits.begin(), lobby_.outfits.end(), outfit);
    onlineOutfitSaved_ = haveOutfit && it != lobby_.outfits.end();
    if (onlineOutfitSaved_) lobby_.outfit = size_t(it - lobby_.outfits.begin());
    // The saved guitar and skin, when this character can still use them.
    lobby_.guitar = lobby_.skin = 0;
    const auto& choices = lobby_.guitarChoices();
    for (size_t i = 0; i < choices.size() && !guitarPick.empty(); ++i)
        if (choices[i].name == guitarPick) {
            lobby_.guitar = i;
            for (size_t k = 0; k < choices[i].skins.size(); ++k)
                if (choices[i].skins[k] == skinPick) lobby_.skin = k;
        }
}

void App::drawLobby() {
    if (!lobbyFont_ && !lobbyFontFailed_ && data_) {
        try {
            lobbyMilos_ = std::make_unique<scene::MiloLibrary>(*data_);
            lobbyCache_ = std::make_unique<gfx::SceneCache>(canvas_.renderer().device());
            lobbyFont_ = std::make_unique<ui::ScreenText>(*data_, *lobbyMilos_, *lobbyCache_);
        } catch (const std::exception& e) {
            SDL_Log("online: the lobby's GH2 font could not start (%s); using the debug canvas", e.what());
            lobbyFont_.reset(), lobbyCache_.reset(), lobbyMilos_.reset();
            lobbyFontFailed_ = true;
        }
    }
    if (lobbyFont_) {
        ui::PortDraw d(canvas_, *lobbyFont_);
        const bool drawn = lobby_.drawGh2(canvas_, d, net_, songs_, lobbyPreview());
        lobbyFont_->collect();
        if (drawn) return;
    }
    lobby_.draw(canvas_, net_, songs_, true, lobbyPreview());
}

LobbyPreview* App::lobbyPreview() {
    if (!lobbyPreview_ && data_) lobbyPreview_ = std::make_unique<LobbyPreview>(*data_);
    return lobbyPreview_.get();
}

void App::onlineSavePrefs() const {
    const std::string f = onlinePrefsFile();
    if (f.empty()) return;
    std::ofstream out(f);
    out << "mode=" << lobby_.mode << "\nhyper=" << (lobby_.hyper ? 1 : 0) << "\nmisssound=" << (lobby_.missSound ? 1 : 0) << "\noutfit=" << lobby_.myOutfit() << "\nguitar=" << lobby_.myGuitar() << "\nskin=" << lobby_.mySkin() << "\n";
}

// With no saved pick, the host starts as punk1 and the guest as rockabill1
// (when this disc has them), so the two do not look the same on stage.
void App::onlineDefaultOutfit(bool host) {
    if (onlineOutfitSaved_) return;
    const auto it = std::find(lobby_.outfits.begin(), lobby_.outfits.end(), host ? "punk1" : "rockabill1");
    if (it != lobby_.outfits.end()) lobby_.outfit = size_t(it - lobby_.outfits.begin());
    else if (lobby_.outfits.size() > 1) lobby_.outfit = host ? 1 : std::min<size_t>(2, lobby_.outfits.size() - 1);
}

// A hash of both players' charts: the two discs must give the same notes.
uint32_t App::chartHash() const {
    uint32_t h = 2166136261u;
    for (const Player* p : {player_.get(), player2_.get()}) {
        if (!p) continue;
        for (const Gem& g : p->chart().gems) {
            const int32_t v[5] = {int32_t(g.tick), int32_t(g.durationTicks), int32_t(g.frets),
                                  int32_t(g.hopo) | int32_t(g.noSustain) << 1 | int32_t(g.players) << 2, int32_t(g.phrase)};
            h = online::hashBytes(v, sizeof v, h);
        }
        const int32_t n = int32_t(p->chart().gems.size());
        h = online::hashBytes(&n, sizeof n, h);
    }
    return h;
}

void App::netInput(online::Input::Kind kind, float t, float value) {
    if (!netPlay_) return;
    net_.sendInput({kind, t, value});
    if (coopOnline() && coopSim_) coopSim_->pushLocal({kind, t, value});  // judged with the other's at the same song time
}

// The online test bot: its presses take the path a controller's take in playerAction (the local player, or the "feel"
// copy in co-op) and go to the other machine, each at the time of its own step.
void App::feedNetBot(float t) {
    if (!netBot_ || !netPlay_ || !controllersLive_ || paused_ || exploded_ || wonSent_ || lostSent_) return;
    Player* p = localPlayer();
    if (!p) return;
    Player* target = coopOnline() ? feel_.get() : p;  // co-op: nothing is judged here, the simulation judges it
    netBot_->feedEach(t, [&](Autoplay::Step::Kind kind, int fret, float st) {
        using K = online::Input::Kind;
        if (target) target->update(st);
        switch (kind) {
        case Autoplay::Step::Down:
            if (target) target->fretDown(fret, st);
            netInput(K::FretDown, st, float(fret));
            break;
        case Autoplay::Step::Up:
            if (target) target->fretUp(fret, st);
            netInput(K::FretUp, st, float(fret));
            break;
        case Autoplay::Step::Strum:
            if (target) target->strum(st);
            netInput(K::Strum, st, 0);
            break;
        }
    });
}

// The analog whammy bar: a message when it moved (at most about 30 a second)
// and always when it comes back to rest.
void App::netWhammy(float value, float t) {
    const uint64_t now = SDL_GetTicksNS();
    const bool released = value < 0.02f && lastWhammySent_ >= 0.02f;
    if (!released && (std::fabs(value - lastWhammySent_) < 0.01f || now - lastWhammyNs_ < 30'000'000ull)) return;
    lastWhammySent_ = value, lastWhammyNs_ = now;
    net_.sendInput({online::Input::Kind::WhammyValue, t, value});
    if (coopOnline() && coopSim_) coopSim_->pushLocal({online::Input::Kind::WhammyValue, t, value});
}

void App::applyRemote(Player& r, const online::Input& in) {
    // The remote player's time only moves forward: an input that came after its
    // moment was already judged is applied now (counted, and shown on screen).
    float te = in.t;
    if (te < remoteClock_) te = remoteClock_, ++lateInputs_;
    r.update(te);
    remoteClock_ = te;
    using K = online::Input::Kind;
    switch (in.kind) {
    case K::FretDown: r.fretDown(std::clamp(int(in.value), 0, 4), te); break;
    case K::FretUp: r.fretUp(std::clamp(int(in.value), 0, 4), te); break;
    case K::Strum: r.strum(te); break;
    case K::StarPower: r.starPowerEngage(in.value > 0.5f, te); break;
    case K::WhammyKey: r.setWhammy(in.value > 0.5f); break;
    case K::WhammyValue: r.setWhammyValue(std::clamp(in.value, 0.0f, 1.0f), te); break;
    }
}

void App::updateRemote(float t) {
    Player* r = remotePlayer();
    if (!r) return;
    const float tr = t - net_.delayMs();
    while (!remoteQ_.empty() && remoteQ_.front().t <= tr) {
        applyRemote(*r, remoteQ_.front());
        remoteQ_.pop_front();
    }
    if (tr > remoteClock_) {
        r->update(tr);
        remoteClock_ = tr;
    }
}

void App::onlineHost() {
    net_.close();
    net_.setLocalCalibrationMs(calibrationMs());
    std::string error;
    const uint16_t port = options_.onlinePort > 0 ? uint16_t(options_.onlinePort) : online::kDefaultPort;
    if (!net_.host(port, error)) {
        lobby_.message = error;
        lobby_.screen = OnlineLobby::Screen::Menu;
        return;
    }
    localSlot_ = 0;
    lobby_.setlist.clear();
    onlineDefaultOutfit(true);
    lobby_.localIps = net::localAddresses();
    lobby_.message.clear();
    lobby_.screen = OnlineLobby::Screen::Waiting;
    SDL_Log("online: hosting on port %d (%s)", int(port), lobby_.localIps.empty() ? "no address found" : lobby_.localIps.front().c_str());
}

void App::onlineJoin() {
    std::string host = lobby_.ip;
    while (!host.empty() && host.back() == ' ') host.pop_back();
    uint16_t port = options_.onlinePort > 0 ? uint16_t(options_.onlinePort) : online::kDefaultPort;
    if (const size_t colon = host.rfind(':'); colon != std::string::npos) {
        const int p = std::atoi(host.c_str() + colon + 1);
        if (p > 0 && p < 65536) port = uint16_t(p);
        host.resize(colon);
    }
    if (host.empty()) {
        lobby_.message = "Digite primeiro o endereço IP do anfitrião.";
        return;
    }
    net_.close();
    net_.setLocalCalibrationMs(calibrationMs());
    std::string error;
    if (!net_.join(host, port, error)) {
        lobby_.message = error;
        return;
    }
    if (SDL_TextInputActive(window_)) SDL_StopTextInput(window_);
    if (const std::string f = lastIpFile(); !f.empty()) std::ofstream(f) << lobby_.ip << "\n";
    localSlot_ = 1;
    onlineDefaultOutfit(false);
    lobby_.message.clear();
    lobby_.screen = OnlineLobby::Screen::Waiting;
    SDL_Log("online: joining %s:%d", host.c_str(), int(port));
}

// Back to the first screen (the connection closed, with a note on why).
void App::onlineLeave(const std::string& message) {
    netPlay_ = false;  // no result for a song cut short
    starting_ = resultPending_ = false;
    if (player_) endSong();
    net_.close();
    lobby_.setlist.clear();
    lobby_.resultNext.clear();
    if (SDL_TextInputActive(window_)) SDL_StopTextInput(window_);
    lobby_.message = message;
    lobby_.screen = OnlineLobby::Screen::Menu;
}

// The main menu's ONLINE: the GH2 menus go down (as when a disc image is loaded) and the lobby is the front end, the
// way --online starts it. Nothing is loaded here that the lobby does not load for itself.
void App::enterOnlineFromMenu() {
    pendingOnline_ = false;
    if (!ui_ || player_ || onlineMode_ || !data_) return;
    SDL_Log("online: from the main menu");
    std::string netError;
    net::init(netError);
    stopMusic();
    unloadVenue();
    dropGameParsers();
    ui_.reset();
    hud_.reset(), track_.reset(), track2_.reset();
    sceneCache_.reset(), milos_.reset();
    trackTried_ = false;
    onlineMode_ = menuOnline_ = true;
    lobby_.fromMenu = true;
    onlineAutoDone_ = false;
    onlineSong_.clear();
    lobby_.screen = OnlineLobby::Screen::Menu;
    lobby_.message.clear();
}

// Back from the lobby's first screen (Esc, or Sair) to GH2's main menu.
void App::leaveOnlineToMenu() {
    if (SDL_TextInputActive(window_)) SDL_StopTextInput(window_);
    net_.close();
    lobbyPreview_.reset();
    lobbyFont_.reset(), lobbyCache_.reset(), lobbyMilos_.reset();
    stopMusic();
    onlineMode_ = menuOnline_ = false;
    lobby_.fromMenu = false;
    onlineAutoDone_ = false;
    options_.startScreen = "main_screen";  // the menus start there, past the splashes
    startUi();
    options_.startScreen.clear();
    if (!ui_) SDL_Log("online: the menus could not start again; showing the song list");
}

// ---- the career co-op's mirrored menus

namespace {
SaveFile hostSaveFile() {
    const char* d = SDL_getenv("GD02_SAVE_DIR");
    return SaveFile(d ? std::string(d) : std::string());
}
}  // namespace

// The host's key C on the song pick: the bands of its career.
void App::careerPickOpen() {
    lobby_.careerNames.clear();
    lobby_.careerSlots.clear();
    lobby_.careerCursor = 0;
    Career c;
    bool corrupt = false;
    if (hostSaveFile().read(c, corrupt)) {
        for (int i = 0; i < Career::kProfiles; ++i) {
            const Career::Profile& p = c.profiles[size_t(i)];
            if (!p.inUse) continue;
            lobby_.careerNames.push_back(p.name + "   $" + std::to_string(p.cash));
            lobby_.careerSlots.push_back(i);
        }
    } else if (corrupt) {
        lobby_.message = "A carreira deste computador está corrompida.";
    }
    lobby_.screen = OnlineLobby::Screen::CareerPick;
    if (!corrupt) lobby_.message.clear();
}

// The host picked a band: the career goes to the guest, then the menus start on both machines.
void App::careerCoopStart(int slot) {
    Career c;
    bool corrupt = false;
    if (!hostSaveFile().read(c, corrupt)) {
        lobby_.message = "Não foi possível ler a carreira.";
        lobby_.screen = OnlineLobby::Screen::Pick;
        return;
    }
    const uint32_t seed = uint32_t(std::time(nullptr)) * 2654435761u ^ uint32_t(SDL_GetTicksNS());
    net_.sendBlob(online::kBlobCareer, c.toText());
    net_.sendMenuStart({seed, uint8_t(slot)});
    mirrorBegin(seed, slot, true);
}

// GH2's menus come up on this machine with the net session kept alive.
void App::mirrorBegin(uint32_t seed, int slot, bool host) {
    SDL_Log("career co-op: the menus start (%s, band %d)", host ? "host" : "guest", slot);
    if (SDL_TextInputActive(window_)) SDL_StopTextInput(window_);
    songPreview("");
    previewSong_.clear();
    lobbyPreview_.reset();
    lobbyFont_.reset(), lobbyCache_.reset(), lobbyMilos_.reset();
    stopMusic();
    mirror_ = true, mirrorHost_ = host, mirrorSeed_ = seed, mirrorSlot_ = slot, mirrorSeq_ = 0;
    mirrorQ_.clear();
    mirrorWaitNs_ = 0, mirrorSyncNs_ = mirrorCareerNs_ = net::nowNs();
    mirrorCareerHash_ = 0;
    onlineMode_ = menuOnline_ = false;
    lobby_.fromMenu = false;
    onlineAutoDone_ = false;
    options_.startScreen = "main_screen";
    startUi();
    options_.startScreen.clear();
    if (!ui_) mirrorEnd("Os menus não puderam começar.");
}

// Back to the plain menus (or a wrong turn: the other player left, the connection dropped).
void App::mirrorEnd(const std::string& why) {
    SDL_Log("career co-op: ended (%s)", why.empty() ? "left" : why.c_str());
    if (net_.state() == online::State::Lobby) net_.sendAbort(why.empty() ? "O outro jogador saiu" : why);
    netPlay_ = false, netCoop_ = false, starting_ = resultPending_ = false;
    if (player_) endSong();
    mirror_ = false;
    mirrorQ_.clear();
    net_.close();
    stopMusic();
    unloadVenue();
    dropGameParsers();
    ui_.reset();
    hud_.reset(), track_.reset(), track2_.reset();
    sceneCache_.reset(), milos_.reset();
    trackTried_ = false;
    options_.startScreen = "main_screen";
    startUi();  // its own career again (a guest's copy of the host's was in memory only)
    options_.startScreen.clear();
    if (!why.empty()) mirrorNote_ = why, mirrorNoteUntilMs_ = SDL_GetTicks() + 8000;
}

// A press on this machine: the host puts it in its own order, the guest asks the host.
void App::mirrorLocalInput(const InputEvent& a) {
    switch (a.action) {
    case Action::Up: case Action::Down: case Action::Left: case Action::Right: case Action::Confirm: case Action::Back:
    case Action::Start: case Action::Fret0: case Action::Fret1: break;
    default: return;  // the yellow, blue and orange frets open other menus on one machine (gamepads, custom songs)
    }
    online::MenuEvent e;
    e.action = uint8_t(a.action);
    e.down = a.down;
    e.player = mirrorHost_ ? 0 : 1;
    if (a.down) SDL_Log("mirror: %s press action %d on '%s'", mirrorHost_ ? "host" : "guest", int(a.action), ui_ ? ui_->currentScreen().c_str() : "-");
    if (mirrorHost_) mirrorQ_.push_back(e);
    else net_.sendMenuInput(e);
}

void App::mirrorApply(const online::MenuEvent& e) {
    InputEvent a{};
    a.action = Action(e.action);
    a.down = e.down;
    a.player = e.player;  // the pad: the host's is 0, the guest's 1 (the controller screen maps them to players 1 and 2)
    a.timestampNs = SDL_GetTicksNS();
    ui_->action(a);
}

// What the two machines must agree on at a still screen.
uint32_t App::mirrorHash() {
    const ui::Session& s = ui_->session();
    std::string t = ui_->currentScreen() + "|" + s.venue + "|" + s.song + "|" + std::to_string(s.players[0].difficulty) + "|" +
                    std::to_string(s.players[1].difficulty) + "|" + std::to_string(s.profileSlot);
    return online::hashBytes(t.data(), t.size());
}

void App::mirrorPump() {
    net_.poll();
    const online::State st = net_.state();
    if (st == online::State::Failed) return mirrorEnd(net_.error());
    if (st == online::State::Closed) return mirrorEnd("O outro jogador saiu.");
    if (auto why = net_.takeAbort()) return mirrorEnd(*why);
    if (!ui_) return;
    ui::Session& s = ui_->session();
    s.careerCoop = true, s.mirrorGuest = !mirrorHost_, s.profileSlot = mirrorSlot_;  // the scripts must not drop the band
    // The host's career is the guest's: when a song changed it (records, cash, unlocks) the host sends it again, so the
    // guest's lists and the two machines' screens stay the same (checked four times a second, outside the song).
    if (!mirrorHost_) {
        if (auto b = net_.takeBlob(); b && b->first == online::kBlobCareer) {
            const std::map<std::string, bool> had = ui_->career().coopAwards;
            if (ui_->career().fromText(b->second)) {
                SDL_Log("career co-op: the host's updated career arrived (%zu bytes)", b->second.size());
                // A co-op reward (a bass) the song just earned: the guest does not run the award itself, so its result screens
                // would skip the "Congratulations" screen the host shows, and the host's presses on it would wait for nothing.
                for (const auto& [guitar, on] : ui_->career().coopAwards)
                    if (on && !(had.count(guitar) && had.at(guitar))) {
                        s.guitarAwards.push_back(guitar);
                        SDL_Log("career co-op: the host earned the reward '%s', shown here too", guitar.c_str());
                    }
            } else SDL_Log("career co-op: the host's updated career could not be read");
        }
    } else if (mirrorMenusLive() && net::nowNs() - mirrorCareerNs_ > 250000000ull) {
        mirrorCareerNs_ = net::nowNs();
        const std::string text = ui_->career().toText();
        const uint32_t h = online::hashBytes(text.data(), text.size());
        if (h != mirrorCareerHash_) {
            if (mirrorCareerHash_ != 0) net_.sendBlob(online::kBlobCareer, text), SDL_Log("career co-op: the career changed, sent to the guest (%zu bytes)", text.size());
            mirrorCareerHash_ = h;
        }
    }
    if (player_) {
        onlineSongPump();  // the song (the menus' game screen)
        if (!mirrorMenusLive()) return;  // still playing; once it is over the result screens are mirrored like any menu
    }
    const std::string screen = ui_->currentScreen();
    const uint64_t now = net::nowNs();
    if (mirrorHost_) {
        for (online::MenuEvent e : net_.takeMenuInputs()) e.player = 1, mirrorQ_.push_back(e);
        while (!mirrorQ_.empty() && ui_->interactive()) {
            online::MenuEvent e = mirrorQ_.front();
            mirrorQ_.pop_front();
            e.seq = ++mirrorSeq_;
            e.screen = screen;
            if (e.down) SDL_Log("mirror: host log #%u action %d player %d on '%s'", e.seq, int(e.action), int(e.player), screen.c_str());
            net_.sendMenuLog(e);
            mirrorApply(e);
            if (e.down && !ui_->interactive()) break;
        }
        // A health check on a still screen when nothing is waiting.
        if (mirrorQ_.empty() && ui_->interactive() && now - mirrorSyncNs_ > 2000000000ull) {
            mirrorSyncNs_ = now;
            net_.sendMenuSync(screen + "|" + std::to_string(mirrorSeq_), mirrorHash());
        }
    } else {
        for (const online::MenuEvent& e : net_.takeMenuLog()) mirrorQ_.push_back(e);
        while (!mirrorQ_.empty() && ui_->interactive() && mirrorQ_.front().screen == screen) {
            const online::MenuEvent e = mirrorQ_.front();
            mirrorQ_.pop_front();
            mirrorSeq_ = e.seq;
            if (e.down) SDL_Log("mirror: guest applies #%u action %d player %d on '%s'", e.seq, int(e.action), int(e.player), screen.c_str());
            mirrorApply(e);
            mirrorWaitNs_ = 0;
            if (e.down && !ui_->interactive()) break;
        }
        if (mirrorQ_.empty()) {
            mirrorWaitNs_ = 0;
        } else {
            if (!mirrorWaitNs_) {
                mirrorWaitNs_ = now;
                SDL_Log("mirror: guest waits: head #%u is for '%s', here '%s', interactive %d, song object %d", mirrorQ_.front().seq,
                        mirrorQ_.front().screen.c_str(), screen.c_str(), int(ui_->interactive()), int(player_ != nullptr));
            }
            if (now - mirrorWaitNs_ > 8000000000ull) {  // the host's screen never came up here: drop the press, say so
                SDL_Log("career co-op: out of step: the host pressed on '%s', this machine is on '%s'", mirrorQ_.front().screen.c_str(), screen.c_str());
                mirrorNote_ = "Menus fora de sincronia (" + mirrorQ_.front().screen + " / " + screen + ")";
                mirrorNoteUntilMs_ = SDL_GetTicks() + 6000;
                mirrorQ_.pop_front();
                mirrorWaitNs_ = 0;
            }
        }
        if (auto sy = net_.takeMenuSync()) {
            const size_t bar = sy->screen.rfind('|');
            const uint32_t seq = bar == std::string::npos ? 0 : uint32_t(std::strtoul(sy->screen.c_str() + bar + 1, nullptr, 10));
            const std::string hostScreen = sy->screen.substr(0, bar);
            if (mirrorQ_.empty() && ui_->interactive() && seq == mirrorSeq_ && (hostScreen != screen || sy->hash != mirrorHash())) {
                SDL_Log("career co-op: out of step at press %u: host '%s' hash %08x, here '%s' %08x", seq, hostScreen.c_str(), sy->hash, screen.c_str(), mirrorHash());
                mirrorNote_ = "Menus diferentes do anfitrião (" + hostScreen + " / " + screen + ")";
                mirrorNoteUntilMs_ = SDL_GetTicks() + 6000;
            }
        }
    }
}

void App::drawMirrorNote() {
    if (mirrorNote_.empty() || SDL_GetTicks() > mirrorNoteUntilMs_ || !ui_ || ui_->headless()) return;
    canvas_.flush();
    ui::ScreenText& t = ui_->screenText();
    t.begin(canvas_.renderer());
    t.draw(canvas_.renderer().materials(), "helveticablack.font", mirrorNote_, 42, 62, 20, {0, 0, 0, 0.8f}, 0x41);
    t.draw(canvas_.renderer().materials(), "helveticablack.font", mirrorNote_, 40, 60, 20, {1, 0.8f, 0.2f, 1}, 0x41);
}

// Typing the address: the keyboard, the paste and the text box.
bool App::onlineText(const SDL_Event& e) {
    if (lobby_.screen == OnlineLobby::Screen::Pick) {
        // Tab: the next setting (a guitar's red button does the same, see onlineAction).
        if (e.type == SDL_EVENT_KEY_DOWN && e.key.key == SDLK_TAB && !e.key.repeat) {
            lobby_.nextRow(net_.role() == online::Role::Host);
            return true;
        }
        // C (host): the career co-op, in GH2's own menus (docs/online.md).
        if (e.type == SDL_EVENT_KEY_DOWN && !e.key.repeat && e.key.key == SDLK_C && net_.role() == online::Role::Host) {
            careerPickOpen();
            return true;
        }
        // A: the marked song onto the setlist; D: take off the last one this player added.
        if (e.type == SDL_EVENT_KEY_DOWN && !e.key.repeat && (e.key.key == SDLK_A || e.key.key == SDLK_D)) {
            setlistLocal(e.key.key == SDLK_A);
            return true;
        }
        return false;
    }
    if (lobby_.screen != OnlineLobby::Screen::EnterIp) return false;
    if (e.type == SDL_EVENT_TEXT_INPUT) {
        lobby_.typeText(e.text.text);
        return true;
    }
    if (e.type != SDL_EVENT_KEY_DOWN && e.type != SDL_EVENT_KEY_UP) return false;
    if (e.type == SDL_EVENT_KEY_DOWN) {
        switch (e.key.key) {
        case SDLK_BACKSPACE: lobby_.backspace(); break;
        case SDLK_RETURN:
        case SDLK_KP_ENTER:
            if (!e.key.repeat) onlineJoin();
            break;
        case SDLK_ESCAPE:
        case SDLK_AC_BACK:
            lobby_.screen = OnlineLobby::Screen::Menu;
            SDL_StopTextInput(window_);
            break;
        case SDLK_V:
            if (e.key.mod & (SDL_KMOD_CTRL | SDL_KMOD_GUI)) {
                if (char* clip = SDL_GetClipboardText()) {
                    lobby_.typeText(clip);
                    SDL_free(clip);
                }
            }
            break;
        default: break;
        }
    }
    return true;  // the keys are the box's while it is open
}

void App::onlineAction(const InputEvent& a) {
    if (!a.down) return;
    using Sc = OnlineLobby::Screen;
    const bool confirm = a.action == Action::Confirm || a.action == Action::Start || a.action == Action::Fret0;
    switch (lobby_.screen) {
    case Sc::Menu:
        if (a.action == Action::Up) lobby_.menu = (lobby_.menu + 2) % 3;
        else if (a.action == Action::Down) lobby_.menu = (lobby_.menu + 1) % 3;
        else if (a.action == Action::Back) menuOnline_ ? leaveOnlineToMenu() : void(running_ = false);
        else if (confirm) {
            lobby_.message.clear();
            if (lobby_.menu == 0) onlineHost();
            else if (lobby_.menu == 1) lobby_.screen = Sc::EnterIp, SDL_StartTextInput(window_);
            else menuOnline_ ? leaveOnlineToMenu() : void(running_ = false);
        }
        break;
    case Sc::EnterIp:
        if (a.action == Action::Back) lobby_.screen = Sc::Menu, SDL_StopTextInput(window_);
        else if (confirm && !lobby_.ip.empty()) onlineJoin();
        break;
    case Sc::Waiting:
        if (a.action == Action::Back) onlineLeave("");
        break;
    case Sc::Pick: {
        const bool isHost = net_.role() == online::Role::Host;
        if (a.action == Action::Back) {
            onlineLeave("");
        } else if (a.action == Action::Fret1) {
            lobby_.nextRow(isHost);  // red: the next setting
        } else if (a.action == Action::Left || a.action == Action::Right) {
            // Each player's own settings (and the host's mode and difficulty).
            if (lobby_.change(isHost, a.action == Action::Right ? 1 : -1)) net_.sendLook(lobby_.myLook());
            onlineSavePrefs();
        } else if (a.action == Action::Fret2) {
            setlistLocal(true);  // yellow: the marked song goes on the setlist
        } else if (a.action == Action::Fret3) {
            setlistLocal(false);  // blue: take off the last one this player added
        } else if (!songs_.empty()) {
            const size_t n = songs_.size();
            if (a.action == Action::Up) lobby_.cursor = (lobby_.cursor + n - 1) % n;
            else if (a.action == Action::Down) lobby_.cursor = (lobby_.cursor + 1) % n;
            else if (confirm && isHost) onlineStartFromLobby();
        }
        break;
    }
    case Sc::CareerPick: {
        const int n = int(lobby_.careerNames.size());
        if (a.action == Action::Back) lobby_.screen = Sc::Pick;
        else if (n > 0 && a.action == Action::Up) lobby_.careerCursor = (lobby_.careerCursor + n - 1) % n;
        else if (n > 0 && a.action == Action::Down) lobby_.careerCursor = (lobby_.careerCursor + 1) % n;
        else if (n > 0 && confirm) {
            if (!net_.clockReady()) lobby_.message = "Medindo a conexão: tente de novo em um segundo.";
            else careerCoopStart(lobby_.careerSlots[size_t(std::min(lobby_.careerCursor, n - 1))]);
        }
        break;
    }
    case Sc::Busy: break;
    case Sc::Result:
        if (a.action == Action::Back) onlineLeave("");
        else if (confirm && net_.role() == online::Role::Host && !lobby_.setlist.empty()) onlineStartFromLobby();
        else if (confirm) lobby_.screen = Sc::Pick, lobby_.message.clear();
        break;
    }
}

// ---- the setlist

// Why `owner` cannot add / take off, "" when he can.
std::string App::setlistCheck(bool add, uint8_t owner, const std::string& song) const {
    const auto& l = lobby_.setlist;
    if (!add) {
        for (const online::SetlistItem& it : l)
            if (it.owner == owner) return {};
        return "Você ainda não pôs nenhuma música na setlist.";
    }
    if (std::none_of(songs_.begin(), songs_.end(), [&](const SongInfo& x) { return x.id == song; })) return "Essa música não existe neste disco.";
    if (l.size() >= online::kMaxSetlist) return "A setlist está cheia (" + std::to_string(online::kMaxSetlist) + " músicas).";
    if (std::any_of(l.begin(), l.end(), [&](const online::SetlistItem& it) { return it.song == song; })) return "Essa música já está na setlist.";
    return {};
}

void App::setlistApply(uint8_t owner, const online::SetlistReq& rq) {
    const bool add = rq.op == online::SetlistReq::Add;
    if (!setlistCheck(add, owner, rq.song).empty()) return;
    auto& l = lobby_.setlist;
    if (add) {
        l.push_back({rq.song, owner});
    } else {
        for (size_t i = l.size(); i-- > 0;)
            if (l[i].owner == owner) {
                l.erase(l.begin() + std::ptrdiff_t(i));
                break;
            }
    }
    net_.sendSetlist(l);
}

void App::setlistLocal(bool add) {
    if (songs_.empty()) return;
    const bool host = net_.role() == online::Role::Host;
    const uint8_t me = host ? 0 : 1;
    const std::string song = songs_[std::min(lobby_.cursor, songs_.size() - 1)].id;
    const std::string why = setlistCheck(add, me, song);
    lobby_.message = why;
    if (!why.empty()) return;
    const online::SetlistReq rq{add ? online::SetlistReq::Add : online::SetlistReq::RemoveLast, add ? song : std::string()};
    if (host) setlistApply(0, rq);
    else net_.sendSetlistReq(rq);
}

// The host starts a song: the first of the setlist (which leaves it), else the one marked in the list.
void App::onlineStartFromLobby() {
    if (!net_.clockReady()) {
        lobby_.message = "Medindo a conexão: tente de novo em um segundo.";
        return;
    }
    size_t index = std::min(lobby_.cursor, songs_.empty() ? size_t(0) : songs_.size() - 1);
    bool changed = false;
    while (!lobby_.setlist.empty()) {
        const std::string id = lobby_.setlist.front().song;
        lobby_.setlist.erase(lobby_.setlist.begin());
        changed = true;
        const auto it = std::find_if(songs_.begin(), songs_.end(), [&](const SongInfo& x) { return x.id == id; });
        if (it != songs_.end()) {
            index = size_t(it - songs_.begin());
            break;
        }
    }
    if (changed) net_.sendSetlist(lobby_.setlist);
    if (songs_.empty()) return;
    lobby_.message.clear();
    lobby_.resultNext.clear();
    net_.sendSetup({songs_[index].id, lobby_.difficulty, lobby_.mode});
    onlineLoad(index, lobby_.difficulty, lobby_.mode);
}

// Loads the song as an online face-off (the host's pick, or the host's choice
// arriving at the guest) and tells the other machine it is ready.
bool App::onlineLoad(size_t index, int difficulty, int mode) {
    lobbyPreview_.reset();  // the lobby's characters are not needed while the song plays
    lobbyFont_.reset(), lobbyCache_.reset(), lobbyMilos_.reset();
    previewSong_.clear();  // loadSong stops the preview music: ask for it again on the next pick
    netPlay_ = true;
    netMode_ = mode == 2 ? DevMode::Coop : mode == 1 ? DevMode::ProFaceOff : DevMode::FaceOff;
    netCoop_ = netMode_ == DevMode::Coop;
    coopSim_.reset();
    coopDelay_ = 0;
    onlineHyper_ = lobby_.hyper;
    onlineMissSound_ = lobby_.missSound;
    // The looks, by slot (the host's is the left): this player's pick and the
    // other's, as it came in the last look message. An outfit, guitar or skin
    // this disc does not list is the song's own.
    auto knownOutfit = [&](const std::string& o) {
        return !o.empty() && std::find(lobby_.outfits.begin(), lobby_.outfits.end(), o) != lobby_.outfits.end() ? o : std::string();
    };
    // A guitar is valid for an outfit as the picker lists it (the grim: the scythe only).
    auto knownGuitar = [&](const std::string& outfit, const std::string& g, const std::string& skin, std::string& guitarOut, std::string& skinOut) {
        guitarOut.clear(), skinOut.clear();
        const bool grim = std::find(lobby_.grimOutfits.begin(), lobby_.grimOutfits.end(), outfit) != lobby_.grimOutfits.end();
        const auto& list = grim && lobby_.grimGuitars.size() > 1 ? lobby_.grimGuitars : lobby_.guitars;
        for (const OnlineLobby::GuitarOpt& opt : list) {
            if (opt.name.empty() || opt.name != g) continue;
            guitarOut = g;
            if (std::find(opt.skins.begin(), opt.skins.end(), skin) != opt.skins.end()) skinOut = skin;
            return;
        }
        if (grim && lobby_.grimGuitars.size() > 1) guitarOut = lobby_.grimGuitars[1].name;  // the grim plays the scythe only (ui/char_select.cpp guitars())
    };
    bandOutfit_ = {}, bandGuitar_ = {}, bandSkin_ = {};
    bandPart_ = {0, 1};
    const online::Look mine = lobby_.myLook(), theirs = net_.remoteLook();
    for (int who = 0; who < 2; ++who) {
        const size_t slot = size_t(who == 0 ? localSlot_ : 1 - localSlot_);
        const online::Look& l = who == 0 ? mine : theirs;
        bandPart_[slot] = l.part == 1 ? 1 : 0;
        bandOutfit_[slot] = knownOutfit(l.outfit);
        knownGuitar(bandOutfit_[slot], l.guitar, l.skin, bandGuitar_[slot], bandSkin_[slot]);
    }
    // An outfit of the grim the lists do not know still plays the scythe.
    for (size_t p = 0; p < 2; ++p)
        if (bandGuitar_[p].empty())
            if (const auto it = outfitCharacter_.find(bandOutfit_[p]); it != outfitCharacter_.end() && it->second == "grim") bandGuitar_[p] = "scythe";
    peerReady_.reset(), remoteEnd_.reset();
    remoteQ_.clear();
    remoteClock_ = -1e9f;
    coopRemoteWm_ = -5000.0f, coopSentWm_ = -1e9f;
    net_.resetRemoteClock();
    lateInputs_ = 0;
    lastWhammySent_ = 0;
    settingsApplied_ = starting_ = onlineAborted_ = resultPending_ = false;
    lobby_.screen = OnlineLobby::Screen::Busy;
    lobby_.busy = "Carregando " + songs_[index].name + "...";
    lobby_.message.clear();
    drawLobby();  // shown before the load, which takes a moment
    message_.clear();
    if (!loadSong(songs_[index], difficulty, false, 1, 1, false)) {
        netPlay_ = false;
        online::Ready bad;
        bad.ok = false;
        bad.note = message_.empty() ? "não foi possível carregar a música" : message_;
        net_.sendReady(bad);
        lobby_.message = "Não foi possível carregar a música: " + bad.note;
        lobby_.screen = OnlineLobby::Screen::Pick;
        return false;
    }
    if (netCoop_ && player_ && player2_ && coopBand_) coopSim_ = std::make_unique<CoopSim>(*player_, *player2_, *coopBand_, song_->endMs, localSlot_);
    myHash_ = chartHash();
    online::Ready me;
    me.hash = myHash_;
    me.controller = input_.lastMode() == ControllerMode::Joypad ? 1 : 0;
    me.forgiving = enhancedValue("hopo_mode") == "forgiving";
    me.calibrationMs = calibrationMs();
    net_.sendReady(me);
    lobby_.busy = "Aguardando o outro jogador...";
    return true;
}

// Both sides loaded: the charts must match; then the other player's judging
// settings go on the remote player, and the host sets the start time.
void App::onlineCheckReady() {
    if (!netPlay_ || !player_ || !player2_ || !peerReady_ || settingsApplied_ || begun_) return;
    const online::Ready r = *peerReady_;
    std::string problem;
    if (!r.ok) problem = "O outro jogador não conseguiu carregar a música: " + r.note;
    else if (r.hash != myHash_) {
        problem = "Os dois discos dão charts diferentes para esta música: os dois jogadores precisam da mesma versão do jogo.";
        net_.sendAbort(problem);
    }
    if (!problem.empty() && mirror_) return mirrorEnd(problem);  // the career co-op: back to the plain menus, with the reason
    if (!problem.empty()) {
        netPlay_ = false;
        endSong();
        lobby_.message = problem;
        lobby_.screen = OnlineLobby::Screen::Pick;
        return;
    }
    Player* rp = remotePlayer();
    rp->setControllerMode(r.controller ? ControllerMode::Joypad : ControllerMode::Guitar);
    rp->setForgivingHopos(r.forgiving);
    rp->setCalibrationMs(r.calibrationMs);
    settingsApplied_ = true;
    if (net_.role() == online::Role::Host) {
        coopDelay_ = netCoop_ ? net_.coopDelayMs() : 0.0f;
        startAtNs_ = net_.sendStart(3000.0f, coopDelay_);
        starting_ = true;
    }
    lobby_.busy = "Aguardando o início...";
}

// endSong() is closing an online song: the final scores go to the other
// machine, and the result waits for theirs.
void App::onlineSongEnded() {
    if (mirror_) {
        // The career co-op: the menus' own result screens read the synchronised simulation; nothing more is awaited.
        if (netCoop_ && begun_) net_.sendClock(1e9f);
        netPlay_ = netCoop_ = starting_ = mirrorBeginAsked_ = false;
        return;
    }
    const bool aborted = onlineAborted_ || !begun_;
    onlineAborted_ = false;
    netPlay_ = false;
    starting_ = false;
    Player* me = localPlayer();
    Player* other = remotePlayer();
    if (aborted || !me || !other) {
        lobby_.message = onlineAborted_ || begun_ ? "Você saiu da música." : "";
        lobby_.screen = OnlineLobby::Screen::Pick;
        return;
    }
    if (netCoop_ && coopBand_) {
        // Co-op: one score for the band; each player's notes are his own.
        localFinal_ = {coopBand_->score(), me->notesHit(), coopBand_->longestStreak()};
        remoteSim_ = {coopBand_->score(), other->notesHit(), coopBand_->longestStreak()};
        coopFinalStars_ = coopBand_->stars();
        coopFinalFailed_ = coopBand_->failed();
    } else {
        localFinal_ = {me->score(), me->notesHit(), me->longestStreak()};
        remoteSim_ = {other->score(), other->notesHit(), other->longestStreak()};
    }
    if (netCoop_) net_.sendClock(1e9f);  // nothing more from this machine: the other's simulation may finish
    net_.sendEnd(localFinal_);
    resultPending_ = true;
    resultAtNs_ = SDL_GetTicksNS();
    lobby_.screen = OnlineLobby::Screen::Busy;
    lobby_.busy = "Aguardando a pontuação do outro jogador...";
    SDL_Log("online: %d late inputs, ping %.0f ms, %llu bytes sent, %llu received", lateInputs_, net_.rttMs(),
            static_cast<unsigned long long>(net_.bytesSent()), static_cast<unsigned long long>(net_.bytesReceived()));
}

void App::onlineResult() {
    const uint64_t waited = SDL_GetTicksNS() - resultAtNs_;
    if (!remoteEnd_ && waited < 6'000'000'000ull) return;
    resultPending_ = false;
    const bool exact = remoteEnd_.has_value();
    const online::Result theirs = exact ? *remoteEnd_ : remoteSim_;
    // Each machine's own judging is the official score; the simulation of the
    // other player here should agree with it (a difference is logged).
    if (exact && theirs.score != remoteSim_.score)
        SDL_Log("online: the other player's score is %d but replaying their inputs here gave %d (difference %d)", theirs.score,
                remoteSim_.score, theirs.score - remoteSim_.score);
    const bool host = net_.role() == online::Role::Host;
    if (netCoop_) {
        char buf[160];
        lobby_.resultTitle = coopFinalFailed_ ? "A MÚSICA FOI PERDIDA" : "VOCÊS TOCARAM A MÚSICA!";
        // The host's count is the official one (a late input could make the guest's differ by a few points).
        const int official = !host && exact ? theirs.score : localFinal_.score;
        std::snprintf(buf, sizeof buf, "Banda: %d pontos  (%d %s, maior sequência %d)", official, coopFinalStars_,
                      coopFinalStars_ == 1 ? "estrela" : "estrelas", localFinal_.longestStreak);
        lobby_.resultLines = {buf};
        std::snprintf(buf, sizeof buf, "Você: %d notas", localFinal_.notes);
        lobby_.resultLines.push_back(buf);
        if (exact) {
            std::snprintf(buf, sizeof buf, "%s: %d notas", host ? "Convidado" : "Anfitrião", theirs.notes);
            lobby_.resultLines.push_back(buf);
            if (theirs.score != localFinal_.score) {
                SDL_Log("online co-op: the band's score is %d here and %d there", localFinal_.score, theirs.score);
            }
        } else {
            lobby_.resultLines.push_back("A pontuação final do outro jogador não chegou.");
        }
        lobby_.screen = OnlineLobby::Screen::Result;
        resultShownMs_ = SDL_GetTicks();
        return;
    }
    auto line = [](const char* who, const online::Result& r) {
        char buf[128];
        std::snprintf(buf, sizeof buf, "%s: %d   (%d notas, maior sequência %d)", who, r.score, r.notes, r.longestStreak);
        return std::string(buf);
    };
    lobby_.resultTitle = localFinal_.score > theirs.score ? "VOCÊ VENCEU!" : localFinal_.score < theirs.score ? "VOCÊ PERDEU" : "EMPATE";
    lobby_.resultLines = {line(host ? "Você (anfitrião)" : "Você", localFinal_), line(host ? "Adversário" : "Adversário (anfitrião)", theirs)};
    if (!exact) lobby_.resultLines.push_back("A pontuação final do outro jogador não chegou: esta é uma estimativa.");
    lobby_.screen = OnlineLobby::Screen::Result;
    resultShownMs_ = SDL_GetTicks();
}

// The network's frame: the connection, the messages, the song's start.
void App::onlinePump() {
    net_.poll();
    using Sc = OnlineLobby::Screen;
    const online::State st = net_.state();
    const bool front = lobby_.screen == Sc::Menu || lobby_.screen == Sc::EnterIp;
    if (st == online::State::Failed) {
        if (!front) onlineLeave(net_.error());
        return;
    }
    if (st == online::State::Closed) {
        if (lobby_.screen == Sc::Result) lobby_.message = "O outro jogador saiu.";
        else if (!front) onlineLeave("O outro jogador saiu.");
        return;
    }
    if (st != online::State::Lobby) return;
    if (lobby_.screen == Sc::Waiting) {
        lobby_.screen = Sc::Pick, lobby_.message.clear();
        lobby_.focus = 0;
        lobby_.part = net_.role() == online::Role::Host ? 0 : 1;  // co-op: the host starts on the guitar, the guest on the bass
        net_.sendLook(lobby_.myLook());  // the other side shows it on stage
        if (net_.role() == online::Role::Host) net_.sendSetlist(lobby_.setlist);
    }
    // Development aid: GD02_COOP_CAREER=<slot>: the host starts the career co-op with that band as soon as the lobby is up.
    if (net_.role() == online::Role::Host && lobby_.screen == Sc::Pick && net_.clockReady())
        if (const char* e = SDL_getenv("GD02_COOP_CAREER"); e && *e) return careerCoopStart(std::atoi(e));
    if (net_.role() == online::Role::Host) {
        while (auto rq = net_.takeSetlistReq()) setlistApply(1, *rq);
    } else if (auto sl = net_.takeSetlist()) {
        lobby_.setlist = *sl;
    }
    // The career co-op: the host's career, then the start of the menus.
    if (net_.role() == online::Role::Guest) {
        if (auto b = net_.takeBlob(); b && b->first == online::kBlobCareer) mirrorCareer_ = std::move(b->second);
        if (auto ms = net_.takeMenuStart()) {
            if (mirrorCareer_.empty()) lobby_.message = "O anfitrião não mandou a carreira.";
            else return mirrorBegin(ms->seed, ms->slot, false);
        }
    }
    if (auto why = net_.takeAbort()) {
        netPlay_ = false;  // cut short: no result
        starting_ = resultPending_ = false;
        if (player_) endSong();
        lobby_.message = *why;
        lobby_.screen = Sc::Pick;
    }
    if (auto setup = net_.takeSetup(); setup && !netPlay_ && net_.role() == online::Role::Guest) {
        auto it = std::find_if(songs_.begin(), songs_.end(), [&](const SongInfo& s) { return s.id == setup->songId; });
        if (it == songs_.end()) {
            online::Ready bad;
            bad.ok = false;
            bad.note = "este disco não tem a música '" + setup->songId + "'";
            net_.sendReady(bad);
            lobby_.message = "O anfitrião escolheu uma música que o seu disco não tem (" + setup->songId + ").";
        } else {
            lobby_.difficulty = setup->difficulty, lobby_.mode = setup->mode;
            onlineLoad(size_t(it - songs_.begin()), setup->difficulty, setup->mode);
        }
    }
    onlineSongPump();
}

void App::onlineSongPump() {
    if (auto r = net_.takeReady()) peerReady_ = *r;
    onlineCheckReady();
    if (auto at = net_.takeStart(); at && netPlay_ && settingsApplied_) {
        startAtNs_ = *at, starting_ = true;
        if (netCoop_) coopDelay_ = net_.startDelayMs() > 0 ? net_.startDelayMs() : 120.0f;
    }
    if (starting_ && netPlay_ && player_ && !begun_ && net::nowNs() >= startAtNs_) {
        starting_ = false;
        if (mirror_) gameBeginNow();  // the menus' own start of the song (encore, devices)
        else beginSong();
    }
    for (const online::Input& in : net_.takeInputs()) {
        if (!netPlay_) continue;
        if (coopOnline() && coopSim_) coopSim_->pushRemote(in);
        else remoteQ_.push_back(in);
    }
    coopRemoteWm_ = net_.remoteClock();  // after the inputs: the ones before a watermark are all in
    if (auto e = net_.takeEnd()) remoteEnd_ = *e;
    if (resultPending_) onlineResult();
}

// The lobby's frame (before and between songs).
void App::onlineFrame() {
    if (!onlineAutoDone_) {
        onlineAutoDone_ = true;
        lobby_.difficulty = difficulty_;
        onlineSetupLobby();
        if (!onlineSong_.empty()) {
            auto it = std::find_if(songs_.begin(), songs_.end(), [&](const SongInfo& s) { return s.id == onlineSong_; });
            if (it != songs_.end()) lobby_.cursor = size_t(it - songs_.begin());
            else std::fprintf(stderr, "%s: no song '%s' (the lobby starts on the first one)\n", app::kProgram, onlineSong_.c_str());
        }
        if (const std::string f = lastIpFile(); !f.empty()) {
            std::ifstream in(f);
            std::getline(in, lobby_.ip);
            while (!lobby_.ip.empty() && (lobby_.ip.back() == '\r' || lobby_.ip.back() == ' ')) lobby_.ip.pop_back();
        }
        if (options_.onlineHost) {
            onlineHost();
        } else if (!options_.onlineJoin.empty()) {
            lobby_.ip = options_.onlineJoin;
            onlineJoin();
        }
    }
    if (lobby_.screen == OnlineLobby::Screen::Busy && starting_) {
        const double left = (double(startAtNs_) - double(net::nowNs())) / 1e9;
        lobby_.busy = left > 0 ? "Começando em " + std::to_string(int(std::ceil(left))) + "..." : "Já!";
    }
    if (lobby_.screen == OnlineLobby::Screen::Result) {
        // The setlist goes on by itself a while after the result (the host's Enter starts it at once).
        constexpr uint64_t kNextAfterMs = 12000;
        if (lobby_.setlist.empty()) {
            lobby_.resultNext.clear();
        } else {
            const bool host = net_.role() == online::Role::Host;
            const uint64_t shown = SDL_GetTicks() - resultShownMs_;
            const int left = shown >= kNextAfterMs ? 0 : int((kNextAfterMs - shown + 999) / 1000);
            std::string name = lobby_.setlist.front().song;
            for (const SongInfo& x : songs_)
                if (x.id == name) name = x.name;
            lobby_.resultNext = "A seguir: " + name + (left > 0 ? "  (em " + std::to_string(left) + " s)" : "");
            if (host && shown >= kNextAfterMs && net_.state() == online::State::Lobby) onlineStartFromLobby();
        }
    }
    onlinePreviewMusic();
    drawLobby();
}

// Modified by YOUR NAME on 2026-11-08: the marked song's preview (songs.dta (preview a b), as in the
// game's song list) plays on the lobby's song pick, a moment after the cursor stops on it.
void App::onlinePreviewMusic() {
    if (player_ || starting_) return;
    if (lobby_.screen != OnlineLobby::Screen::Pick || songs_.empty()) {
        if (!previewSong_.empty()) songPreview(""), previewSong_.clear();
        return;
    }
    const std::string& id = songs_[std::min(lobby_.cursor, songs_.size() - 1)].id;
    const uint64_t now = SDL_GetTicks();
    if (id != lobbyPreviewWant_) lobbyPreviewWant_ = id, previewWantMs_ = now;
    if (lobbyPreviewWant_ == previewSong_ || now - previewWantMs_ < 350) return;
    previewSong_ = lobbyPreviewWant_;
    songPreview(previewSong_);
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
