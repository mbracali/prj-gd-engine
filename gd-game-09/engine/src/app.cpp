// SPDX-License-Identifier: LicenseRef-GDE-PolyForm-NC-1.0.0-plus-terms
// Guitar Dream Engine, https://github.com/mbracali/prj-gd-engine. See LICENSE and LICENSE-ADDITIONAL-TERMS.md.
#include "app.h"

#include <SDL3/SDL.h>

#include <algorithm>
#include <atomic>
#include <bit>
#include <random>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <functional>
#include <map>
#include <optional>
#include <set>
#include <memory>
#include <mutex>
#include <sstream>
#include <stdexcept>
#include <string>
#include <thread>
#include <vector>

#include "app_ids.h"
#include "audio/audio_device.h"
#include "audio/mixer.h"
#include "audio/synth.h"
#include "char/rig.h"
#include "char/character.h"
#include "char/midi_parser.h"
#include "data/dta.h"
#include "data/game_data.h"
#include "gd/core/render/screen_fit.h"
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
#include "game/p9_director.h"
#include "game/crowd.h"
#include "game/world.h"
#include "game/world_driver.h"
#include "input/input.h"
#include "platform/app_icon.h"
#include "platform/disc_picker.h"
#include "platform/paths.h"
#include "render/tutorial_tv.h"
#include "render/canvas.h"
#include "render/core_backend.h"
#include "render/highway.h"
#include "render/hud_view.h"
#include "render/scene_gpu.h"
#include "render/track_view.h"
#include "render/anim_rate.h"
#include "render/rb_hud_view.h"
#include "render/rb_track_view.h"
#include "render/vocal_track_view.h"
#include "render/crowd_view.h"
#include "audio/vocal_input.h"
#include "game/vocal_player.h"
#include "game/rb_bonus.h"
#include "render/band_view.h"
#include "render/venue_view.h"
#include "scene/milo.h"
#include "scene/ui_styles.h"
#include "script/script.h"
#include "tests/walktest.h"
#include "ui/enhanced_panel.h"
#include "ui/screen_text.h"
#include "ui/ui_host.h"
#include "render/char_skin.h"
#include "ui/rb_meta.h"
#include "ui/ui_manager.h"
#include "render/ui_view.h"
#include "scene/ui_objects.h"
#include "ui/natives.h"
#include "video/wmv_player.h"

// The premade an RB band member was built from (game/rb_band.cpp).
std::string rbMemberPrefab(const void* member);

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
// the menus, development aid GD09_MODE=faceoff|proface|coop|practice plays
// that mode with a second, autoplaying player (GD09_DIFF2=0..3 its
// difficulty, GD09_PARTS=<p0>,<p1> the co-op parts, e.g. guitar,bass).
enum class DevMode { Single, FaceOff, ProFaceOff, Coop, Practice };
DevMode devMode() {
    const char* m = SDL_getenv("GD09_MODE");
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

// GD09-107: each camera rule fix has its own switch; GD09_CAMRULES_LEGACY=1
// turns them all off (the camera as in 1.1.15).
static bool camLegacy(const char* name) { return envOn(name) || envOn("GD09_CAMRULES_LEGACY"); }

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
        for (int ch : a.crowdChannels) tracks[c].crowd = tracks[c].crowd || size_t(ch) == c;  // RB2's crowd volume (C12)
        for (int ch : channelsOf("vocals")) tracks[c].vocals = tracks[c].vocals || size_t(ch) == c;
    }
    return tracks;
}

// A player's chart: the instrument's PART track (songs.dtb's instrument
// symbols guitar / bass / drum / vocals) [C data].
Part partFor(const Song& song, const std::string& instrument, bool coop) {
    (void)coop;
    if (instrument == "bass" && song.hasPart[size_t(Part::Bass)]) return Part::Bass;
    if ((instrument == "drum" || instrument == "drums") && song.hasPart[size_t(Part::Drums)]) return Part::Drums;
    if ((instrument == "vocals" || instrument == "harmony") && song.hasPart[size_t(Part::Vocals)]) return Part::Vocals;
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

// The menus' music streams (a song's preview, the meta loops, the credits)
// open off the frame: reading, deciphering and opening a song's mogg took
// 100..240 ms on the main thread, a stutter at every preview the song list
// started (GD09-073). RB streams them from the disc too. One stream opens
// at a time; a request while one opens replaces the waiting one (scrolling
// down the list), and only the latest request is played.
class MusicLoader {
public:
    struct Request {
        std::string key, arkPath;
        double startMs = 0, endMs = 0, fadeMs = 0;
    };
    ~MusicLoader() { join(); }
    void request(const GameData& data, Request r) {
        data_ = &data;
        want_ = std::move(r);
        wanted_ = true;
        if (!thread_.joinable() && !legacyDone_) start();
    }
    void cancel() { wanted_ = false; }
    // The stream of the latest request once it is open (its key in `key`), else null.
    std::unique_ptr<LoopSource> poll(std::string& key) {
        std::unique_ptr<LoopSource> out;
        if ((thread_.joinable() || legacyDone_) && done_) {
            if (thread_.joinable()) thread_.join();
            legacyDone_ = false;
            if (!error_.empty()) {
                SDL_Log("music %s: %s", job_.key.c_str(), error_.c_str());
                // A request that failed to open must not be retried every frame
                // (that was the "File not in archive" spam): drop it unless a
                // newer request has since replaced it.
                if (job_.key == want_.key) wanted_ = false;
            }
            if (wanted_ && result_ && job_.key == want_.key) out = std::move(result_), key = job_.key, wanted_ = false;
            result_.reset();
        }
        if (wanted_ && !thread_.joinable() && !legacyDone_) start();
        return out;
    }
    void join() {
        if (thread_.joinable()) thread_.join();
        result_.reset();
    }

private:
    void start() {
        job_ = want_;
        done_ = false;
        error_.clear();
        if (SDL_getenv("GD09_MUSIC_LEGACY")) {  // the code before: opened on the frame that asks
            try {
                result_ = std::make_unique<LoopSource>(std::make_unique<VorbisStream>(data_->read(job_.arkPath)), job_.startMs, job_.endMs, job_.fadeMs);
            } catch (const std::exception& e) {
                error_ = e.what();
            }
            done_ = true;
            legacyDone_ = true;
            return;
        }
        thread_ = std::thread([this, job = job_, data = data_] {
            try {
                auto s = std::make_unique<VorbisStream>(data->read(job.arkPath));
                result_ = std::make_unique<LoopSource>(std::move(s), job.startMs, job.endMs, job.fadeMs);
            } catch (const std::exception& e) {
                error_ = e.what();
            }
            done_ = true;
        });
    }
    const GameData* data_ = nullptr;
    Request want_, job_;
    bool wanted_ = false;
    std::thread thread_;
    std::atomic<bool> done_{false};
    bool legacyDone_ = false;
    std::unique_ptr<LoopSource> result_;
    std::string error_;
};

// Enhanced > Graphics / Audio Backend as this start of the game uses them
// (startupGraphicsBackend / startupAudioBackend in app.h): read from
// enhanced.json once, at the start of App::run (each restart reads it again).
struct StartupBackends {
    bool latched = false;
    std::string graphics = gfx::backendId(gfx::kDefaultBackend), audio = audiodev::kDefaultBackend;
};
StartupBackends& startupBackends() {
    static StartupBackends b;
    return b;
}
void latchStartupBackends();
// The walk test's own save folder (GD09_SAVE_DIR), made once a process: a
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
    bool micConnected() override {
        if (mic_ || SDL_getenv("GD09_VOCALS_FILE")) return true;
        // Probed at most every 5 s (opening a capture device is slow).
        const double now = double(SDL_GetTicksNS()) / 1e9;
        if (now - micProbeAt_ > 5.0) {
            micProbeAt_ = now;
            VocalInput probe;
            std::string err;
            micProbed_ = probe.open(startupAudioBackend() == "miniaudio" ? "miniaudio" : "sdl3", err);
        }
        return micProbed_;
    }
    bool micTalking() override { return mic_ && micLoud_; }
    double micProbeAt_ = -1e9;
    bool micProbed_ = false, micLoud_ = false;
    bool voicePlaying() override;
    void stopVoice() override;
    void pauseVoice(bool paused) override;
    unsigned playerFrets(int player) override { return player >= 0 && player < 2 ? padFrets_[size_t(player)] : 0u; }
    int playerStrums(int player) override { return player >= 0 && player < 2 ? padStrums_[size_t(player)] : 0; }
    const Player* gamePlayer(int index) const override {
        if (index >= 1 && size_t(index - 1) < seats_.size()) return seats_[size_t(index - 1)].player.get();
        return index == 0 ? player_.get() : player2_.get();
    }
    SongResult lastResult(int index) const override { return index >= 0 && index < 2 ? lastResult_[size_t(index)] : SongResult{}; }
    std::array<SongResult, 2> lastResult_{};
    const BandPerformer* gameBand() const override { return coopBand_.get(); }
    int gameCounter(int player, const std::string& key) const override;
    // GD09_FORCE_SHOT: a CamShot by name, or #N the venue's N-th BandCamShot by name.
    const scene::CamShot* forcedShot(const std::string& spec) const;
    void setPlayerSwitch(int index, const std::string& name, bool on) override {
        Player* p = index == 0 ? player_.get() : player2_.get();
        if (!p) return;
        // A3-012: RB2's tutorials' enable_controller / disable_controller.
        if (name == "controller") {
            controllerOff_[size_t(index == 0 ? 0 : 1)] = !on;
            return;
        }
        if (name == "whammy_star_power") p->setWhammyStarPowerEnabled(on);
        else if (name == "mercury_switch") p->setMercurySwitchEnabled(on);
    }
    void setPlayerStarPower(int index, const std::string& what, float value) override {
        Player* p = index == 0 ? player_.get() : player2_.get();
        if (!p) return;
        // GD09-073's Overdrive walks: the singer's meter, and a shout (loud, no pitch) for `value` ms.
        if (what == "vocal_meter") {
            if (vocal_) vocal_->setOverdriveMeter(value);
            return;
        }
        if (what == "vocal_shout") {
            voiceShoutUntilMs_ = lastT_ + value;
            return;
        }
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
    std::array<bool, 2> controllerOff_{};
    void tutorialBreStrike(int index, int lane, bool sound) override {
        if (index != 0 || !rbBonus_) return;
        rbBonus_->codaStrike(lane, lastT_);
        if (sound) playSfx("drum_hit");
    }
    void setMusicPaused(bool paused) override {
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
    void menuMovie(const std::string& name) override {
        if (name.empty() || !data_) return menuMovie_.close();
        if (name == menuMovie_.name()) return;
        std::string error;
        if (!menuMovie_.open(*data_, name, error)) SDL_Log("menu movie %s: %s", name.c_str(), error.c_str());
    }
    bool drawMenuMovie() override { return menuMovie_.draw(canvas_); }
    uint32_t texMovie(const std::string& name) override {
        if (name.empty() || !data_) return 0;
        if (name != texMovie_.name()) {
            if (name == texMovieFailed_) return 0;
            std::string error;
            if (!texMovie_.open(*data_, name, error)) {
                SDL_Log("tex movie %s: %s", name.c_str(), error.c_str());
                texMovieFailed_ = name;
                return 0;
            }
            SDL_Log("tex movie %s: playing", name.c_str());
        }
        return texMovie_.texture(canvas_);
    }
    void applyOptions(float band, float guitar, float fx, bool lefty0, bool lefty1, int syncOffsetMs) override;
    void applyStemVolumes(float crowd, float vocals) override { mixer_.setStemVolumes(crowd, vocals); }
    bool padConnected(int pad) override { return input_.padConnected(pad); }
    bool padKeyboardOnly(int pad) override { return input_.padConnected(pad) && !input_.padHasDevice(pad); }
    int controllerType(int pad) override;
    bool padIsGamepad(int pad) override;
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
    // --inputcapture (GD09-058): no disc; every raw controller / key event and
    // the song input path's result to input-capture.txt, on screen too.
    void startCapture();
    void frameCapture();
    bool capture_ = false;
    std::ofstream captureOut_;
    std::string captureFile_;
    std::vector<std::string> captureTail_;
    std::array<int, 8> captureCounts_{};  // strums, frets 1..5, whammy, Overdrive
    bool loadSong(const SongInfo& info, int difficulty, bool autoplay, float band, float guitar, bool fastIntro);
    void beginSong();
    bool startSong(size_t index);
    void endSong();
    void setupPractice();
    float practiceBackgroundDb() const;
    void makeGameParsers();
    void dropGameParsers();
    void loadGameParsers(const SongInfo& info, const SongAudio& audio);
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
    bool inputLog_ = false;  // GD09_INPUTLOG=1: every input action
    double mouseMovedMs_ = -1e9;
    void playerAction(const InputEvent& a);
    void updateSong(float t);
    void updateIntro(float t);
    void gameSounds(int player, const std::vector<PlayerEvent>& events);
    void gameCallbacks(int player, const std::vector<PlayerEvent>& events, size_t k);
    float songClock();
    void frameSong();
    void frameUi();
    bool injectDeviceKey(const MenuKeys::Key& k);
    int movieTick();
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
    // The graphics backend that draws now (after any fallback).
    std::string graphicsBackendNow() const { return gfx::backendId(gfx::rendererBackend()); }
    // The audio backend that plays now (after any fallback; the asked one
    // while nothing plays).
    static std::string audioBackendNow() {
        const std::string b = audiodev::backend();
        return b.empty() ? audiodev::askedBackend() : b;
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
    // The rules each instrument plays by (D127, GD09-104): its (points ...)
    // and its streak multipliers, rulesForInstrument (the bass's to 6x, RB's
    // bass super streak); the selftest always used them, the game played
    // every part by the singleplayer table (4x). GD09_PARTRULES_LEGACY=1:
    // rules_ for every part. partRules_[n]: player_ / player2_'s.
    Rules partRules_[2];
    Rules rulesFor(Part part) const {
        static const bool legacy = envOn("GD09_PARTRULES_LEGACY");
        if (legacy) return rules_;
        return rulesForInstrument(rules_, part == Part::Drums ? "drum" : part == Part::Bass ? "bass" : part == Part::Vocals ? "vocals" : "guitar");
    }
    std::vector<SongInfo> songs_;
    bool running_ = true;
    bool restart_ = false;  // Enhanced's Restart Now: runApp starts the game again
    bool skipBootIntro_ = false;  // Enhanced > Skip Intro, read once when the menus start
    int exitCode_ = 0;
    // The first screen (no disc image yet): the file dialog and its last error.
    DiscPicker picker_;
    std::string dataMessage_;

    // GH2's front end (ui/ui_manager.h); GD09_DEBUG_MENU=1 shows the debug
    // song list instead.
    std::unique_ptr<ui::UiManager> ui_;
    bool debugMenu_ = false;
    double uiStartMs_ = 0;
    MenuKeys menuKeys_;
    int escapes_ = 0;  // Back presses in a row on the main menu (three quit)
    SDL_JoystickID virtualPad_ = 0;  // GD09_VIRTUAL_PAD's controller (GD09_KEYS "j" items)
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
    // Rock Band's vocals (wave 02): the judge, the voice and the track;
    // player_ carries the judge's numbers (Player::setExternal).
    std::unique_ptr<RbBonus> rbBonus_;  // solos, drum fills, the Big Rock Ending (wave 02)
    // Rock Band's band (wave 02): players 2..4, each on its own part, track
    // and judge; player_ stays player 1 [I: RB's band rules, docs/parity.md].
    struct RbSeat {
        std::string part;
        int pad = 1, difficulty = 3;
        std::unique_ptr<Rules> rules;  // its instrument's (D127); before player: it outlives it
        std::unique_ptr<Player> player;
        std::unique_ptr<VocalPlayer> vocal;
        bool harmony = false;  // card C6: the harmonies drawn (part "harmony")
        std::unique_ptr<VocalInput> mic;
        std::unique_ptr<Autoplay> bot;
        std::unique_ptr<RbTrackView> track;
        std::unique_ptr<RbBonus> bonus;
        float rating = 0.5f, pitch = -1, loud = 0;
        int phrasesHit = 0;
        const char* lastRating = nullptr;
        float lastRatingMs = -1e9f;
        bool out = false;  // failed out, waiting for a save
    };
    std::vector<RbSeat> seats_;
    std::vector<GameSetup::RbMember> rbBandSetup_;
    bool player0Out_ = false;
    // Card C6: player 0 sings the harmonies (part "harmony": seldiff's
    // Harmony, --part harmony, GD09_HARMONY=1) on a song with 2+ parts.
    bool harmony_ = false;
    void harmonyParts(VocalTrackView::State& vs, bool on) const {
        if (!on || !song_ || song_->harmonyParts < 2) return;
        vs.partCount = song_->harmonyParts;
        for (int k = 0; k < vs.partCount; ++k) vs.parts[k] = &song_->harmony[size_t(k)];
    }
    float rbTrackDiff_ = -1;  // the mean difficulty the gem tracks were configured for
    int rbTrackCount_ = 0;    // card C42: the gem tracks' count they were configured for (N_player_wide)
    std::array<int, 4> fails_{};
    std::array<float, 4> outMs_{};

    int unisonBonuses_ = 0, saves_ = 0;
    std::map<int, std::pair<int, int>> unison_;  // an Overdrive phrase's start tick -> (captured, players with it)
    std::vector<std::pair<std::string, float>> bandNotices_;
    void makeSeats(bool autoplay);
    void updateSeats(float t, bool over, const std::vector<PlayerEvent>& events0);
    void drawSeats(float t, float speed);
    void drawBandHud(float t);
    Player* seatPlayer(int pad);
    std::unique_ptr<VocalPlayer> vocal_;
    std::unique_ptr<VocalInput> mic_;
    VocalTrackView vocalView_;
    float vocalRating_ = 0.5f, voicePitch_ = -1, voiceLoud_ = 0;
    float voiceShoutUntilMs_ = -1e30f;
    float botFillStrikeMs_ = -1e30f;  // the autoplay drummer's last fill strike
    int botFillLane_ = 0;  // a walk's shout into the "microphone" (setPlayerStarPower vocal_shout)
    const char* vocalRatingName_ = nullptr;
    float vocalRatingMs_ = -1e9f;
    int vocalPhrasesHit_ = 0;
    void updateVocals(float t);
    void drawRbTracks(float t, float speed);
    void drawRbNotices(float t);
    void drawRbTrack0(float t, float speed);
    int rbTrackFrames_ = 0;  // frames RB's instrument track drew (the walks)
    // RB's track intro (ui/game.dta intro_start: on_extend at song time 0;
    // intro_skip: at once) and each gem track's intro.trig delay
    // (gem_track.dta play_intro: 0.25 s x index + 0.05 s when $game.play_mode
    // is coop, else 0.55 s) [C data].
    float rbExtendMs_ = -1e30f;
    std::vector<const scene::CamShot*> rbIntroChain_;  // the song's intro shots (walk check)
    bool rbShotsPicking_ = false;  // GD09_INTRO_LEGACY: targets for the VENUE track's picks only
    // The world frames' shots from the song's load (GD09-098 walk check):
    // each change of shot (or of the clock's start) with the song time.
    struct ShotSpan {
        std::string shot;
        float fromMs = 0, toMs = 0;
        bool begun = false;
        int frames = 0;
    };
    std::vector<ShotSpan> rbShotSpans_;
    double rbIntroStartMs_ = 0;
    void recordShotSpan();
    int rbIntroErrors(bool print) const;
    // The delay is coop's for every coop play_mode (a solo player too: RB's
    // solo modes play coop, modes.dta), 0.55 s for the h2h modes only; the
    // port gave a solo player 0.55 s, so its meters stood half a second
    // without the track (GD09-098). GD09_INTRO_LEGACY=1: as before.
    float rbIntroAt(int index) const {
        static const bool legacy = SDL_getenv("GD09_INTRO_LEGACY") != nullptr;
        const bool h2h = legacy ? seats_.empty() : mode_ == DevMode::FaceOff || mode_ == DevMode::ProFaceOff;
        // Card C42: a band's gem tracks (more than one) rise 0.1 s earlier,
        // left at -0.05, centre 0.20, right 0.45 s: the original's tracks
        // show first at song 0.18 / 0.35 / 0.6 and are in place by 0.52 /
        // 0.77 / 0.95, ours were 0.08 - 0.15 s behind [captures b4].
        // GD09_BANDINTRO_LEGACY=1: as solo.
        static const bool bandLegacy = SDL_getenv("GD09_BANDINTRO_LEGACY") != nullptr;
        const bool band = !legacy && !bandLegacy && (seats_.size() + (vocal_ ? 0 : 1)) > 1 &&
                          std::count_if(seats_.begin(), seats_.end(), [](const RbSeat& q) { return !q.vocal; }) + (vocal_ ? 0 : 1) > 1;
        return rbExtendMs_ + (h2h ? 550.0f : 250.0f * float(index) + (band ? -50.0f : 50.0f));
    }
    // Card C42: the gem tracks' places on screen, left to right: guitar,
    // drums, bass, as the original's 3-track band (P1 guitar left, P3 drums
    // centre, P2 bass right) [captures b4 / b3; I: other line-ups keep that
    // relative order]. `seat` -1 is the first player's track, else the seat.
    // GD09_BANDORDER_LEGACY=1: the players' order.
    int rbTrackSpot(int seat) const {
        static const bool legacy = SDL_getenv("GD09_BANDORDER_LEGACY") != nullptr;
        auto rank = [](const std::string& p) { return p.rfind("guitar", 0) == 0 ? 0 : p.rfind("drum", 0) == 0 ? 1 : p.rfind("bass", 0) == 0 ? 2 : 3; };
        std::vector<std::pair<int, int>> v;  // (rank, seat)
        if (!vocal_) v.push_back({legacy ? 0 : rank(parts_[0]), -1});
        for (size_t i = 0; i < seats_.size(); ++i)
            if (!seats_[i].vocal) v.push_back({legacy ? 0 : rank(seats_[i].part), int(i)});
        std::stable_sort(v.begin(), v.end(), [](const auto& a, const auto& b) { return a.first < b.first; });
        for (size_t k = 0; k < v.size(); ++k)
            if (v[k].second == seat) return int(k);
        return 0;
    }
    MenuMovie menuMovie_;       // the menus' background video (movie_panel)
    MenuMovie texMovie_;        // RB2's TexMovie (the shell's backdrop video in shell_movie.tex)
    std::string texMovieFailed_;
    int songLoads_ = 0;         // songs loaded (the walks: a key must not reload the song, GD09-024)
    int menuVenueSounds_ = 0;   // venue sounds played before the first song (the walks: none at boot, GD09-023)
    float overdriveDrainMs() const;
    int rbStars(const Player* p) const;
    float rbStarProgress(const Player* p) const;
    float rbStarsOrProgress(const Player* p, bool progress) const;  // whole stars + the share to the next (the HUD's sweep)
    // The song's audio for the mixer: a native song's VorbisStream, or a
    // foreign song's AudioSource (additive songs, game/foreign_songs.h).
    std::unique_ptr<AudioSource> pendingStream_;
    ForeignLibrary foreignLib_;  // additive songs: the discs the launcher shared (GDALL-042)
    float bandVolume_ = 1, guitarVolume_ = 1;
    int syncOffsetMs_ = 0;
    // Enhanced Options > Audio / Video Calibration (ms, + late): the heard
    // delay moves the judging, the seen delay draws the highway ahead.
    int audioOffsetMs_ = 0, videoOffsetMs_ = 0;
    // GH2's sync offset (options, the lag screen stores -lag) less the
    // calibrated audio delay: the watcher's input offset (+0x2c).
    float calibrationMs() const { return float(syncOffsetMs_ - audioOffsetMs_); }
    double leadInMs_ = kLeadInMs;
    bool fastIntro_ = false;
    // The intro (beginSong): extend_track's song time, sent yet; the
    // controllers live yet, and the frets held while they were not (synced
    // when they come on).
    float extendAtMs_ = float(kTrackExtendMs);
    bool extendSent_ = false, controllersLive_ = false;
    std::array<uint32_t, 2> heldBeforeLive_{};
    // Without the menus: track_panel.dta's intro sounds, played by the program.
    int introSfx_ = 0;
    // A3-012: the song's EVENTS texts sent to the game's sinks in a tutorial.
    size_t tutEvent_ = 0;
    float tutEventMs_ = -1e30f;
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
    float trackSpeed() const {
        if (!player2_) return rules_.trackSpeed[size_t(difficulty_)];
        return (rules_.trackSpeed[size_t(difficulties_[0])] + rules_.trackSpeed[size_t(difficulties_[1])]) * 0.5f;
    }
    Autoplay* botFor(const Player* p) {
        for (const RbSeat& st : seats_)
            if (st.player.get() == p) return st.bot.get();
        return p == player_.get() ? bot_.get() : bot2_.get();
    }
    bool songLost() const { return coopBand_ ? coopBand_->failed() : player_ && player_->failed(); }
    bool songLostForUi() const override { return songLost(); }
    // Development aid: GD09_FAIL_AT=<song ms> fails the song then.
    float failAtMs_ = 1e30f;
    uint64_t failTicks_ = 0;
    bool exploded_ = false;
    // The UI's song: the game events sent so far, the outro, the counts.
    bool begun_ = false, wonSent_ = false, lostSent_ = false, outroSent_ = false, spReadySent_ = false;
    uint64_t overNs_ = 0, outroAtNs_ = 0;
    float overT_ = 0;
    bool musicPaused_ = false;
    int spPhrases_[2] = {}, spStarted_[2] = {}, streaksBroken_[2] = {};
    float lastT_ = 0;
    // Development aid: GD09_KEYS="<song ms>:<key>,..." (game/key_script.h)
    // plays scripted guitar input in every song, at exact song times.
    KeyScript keys_;
    // The song screen: GH2's own highway and HUD (render/track_view.h,
    // render/hud_view.h), loaded with the first song; gd01's debug highway
    // (render/highway.h) with GD09_DEBUG_HIGHWAY=1, or when GH2's scenes
    // cannot be loaded.
    Highway highway_;
    bool debugHighway_ = false;
    bool trackTried_ = false;
    std::string trackLayout_;
    std::unique_ptr<scene::MiloLibrary> milos_;
    std::unique_ptr<gfx::SceneCache> sceneCache_;
    std::unique_ptr<TrackView> track_;
    std::unique_ptr<HudView> hud_;
    // Rock Band's highway (render/rb_track_view.h), when GH2's is not on the disc.
    std::unique_ptr<RbTrackView> rbTrack_;
    // Rock Band's in-song HUD (render/rb_hud_view.h, GD09-058).
    std::unique_ptr<RbHudView> rbHud_;
    RbHudView::State rbHudState(float t) const;
    void drawRbHud(float t);
    // The walks' HUD check (GD09-058): each element drawn alone, its pixels'
    // box against the box its milo data gives; the shown values against
    // the players' (rb_hud_* counters).
    void rbHudProbe();
    bool rbHudProbeDue_ = false;
    float rbHudNextProbeMs_ = 15000;
    int rbHudProbes_ = 0, rbHudBoxes_ = 0, rbHudBoxErrPx_ = 0, rbHudValueErrors_ = 0;
    int rbNowBarGemPx_ = -1, rbNowBarCoverPct_ = -1;  // the now-bar probe (rbHudProbe)
    // The walks' highway and crowd probes (GD09-070 / GD09-071, rb_highway
    // and rb_crowd; GD09_METER_PROBE / GD09_TAIL_PROBE / GD09_CROWD_PROBE=1):
    // under the frame, each part alone over magenta, its pixels measured.
    void rbProbes();
    struct RbProbeStats {
        std::vector<std::pair<float, float>> meter;  // (song ms, Overdrive meter luma) a frame
        int meterJumps = 0, meterFlickers = 0, meterBeats = 0, meterFrames = 0;
        int starTails = 0, starTailsWrong = 0;   // summed over the frames
        int tailPx = 0, tailChromaPct = -1;       // the last star-tail probe
        int crowdPx = 0, crowdPxMax = 0, crowdProbes = 0, crowdFrames = 0, crowdCharsMax = 0;
        int trackOrderErrors = 0, trackOrderParts = 0, hudOrderInversions = 0, hudOrderDirs = 0;
    } rbProbe_;
    // The venue behind the track (M8): set by the venue code once a venue is
    // loaded; draws the world with the renderer, materials with
    // DrawContext::hdr = `hdr` (GH2's HDR buffer, render/post_fx.h).
    std::function<void(gfx::Renderer& r, bool hdr)> worldDraw_;
    // The venue (game/venue.h, game/world.h, render/venue_view.h): without
    // the menus the song's (venues::forSong, GD09_VENUE), else world_panel's.
    std::unique_ptr<gfx::SceneCache> venueCache_;
    std::unique_ptr<Venue> venue_;
    std::unique_ptr<World> world_;
    std::unique_ptr<VenueView> venueView_;
    std::unique_ptr<scene::MiloLibrary> labelLib_;  // without the menus (--song): the labels' resources
    std::unique_ptr<scene::UiStyles> labelStyles_;
    std::unique_ptr<scene::Locale> labelLocale_;
    std::unique_ptr<gfx::UiView> venueLabels_;  // RB2's venue labels' styles (VenueView::setLabelDrawer)
    // The camera director and the lighting presets (M8 phase 2; game/camera_director.h, game/light_presets.h).
    std::unique_ptr<CameraDirector> director_;
    // Rock Band's shots by category (BandCamShot category: INTRO, NORMAL,
    // directed_guitar, WIN ...), and the VENUE track's cursor (rbShots()).
    std::map<std::string, std::vector<const scene::CamShot*>> rbShots_;
    size_t rbVenueNote_ = 0, rbVenueEvent_ = 0;
    uint32_t rbShotSeed_ = 1;
    bool rbWinShot_ = false, rbLoseShot_ = false;
    // Audit 3 B2/C: the win chain (WIN_PRE, one WIN per player forced to
    // 60/50/40/30 frames, WIN_POST) or the LOSE shot, each with its length
    // (ms), played on the wall clock from rbEndChainNs_; rbEndChainMs_ the
    // whole chain (-1 not built): game_outro when it has run.
    std::vector<std::pair<const scene::CamShot*, float>> rbEndChain_;
    size_t rbEndChainIx_ = 0;
    uint64_t rbEndChainNs_ = 0;
    float rbEndChainMs_ = -1;
    void rbBuildEndChain(bool won, float t);
    void rbStepEndChain();
    float rbNextCamMs_ = -1e9f;
    std::set<const scene::CamShot*> rbShotUsed_;
    // GD09-107: worldbase.dta's $camera.directed_cut (the intro, a directed
    // cut, WIN / LOSE set it; pick_new_shot clears it), the shots started
    // this song (one_time_played), the venue's disabled shots (WorldDir
    // camshot_overrides), the song's directed cuts timed by their zero_time
    // (midi_parsers.dta's text), the time rbShots last ran.
    bool rbDirected_ = false, rbPendingPick_ = false;
    std::set<const scene::CamShot*> rbOneTimePlayed_, rbVenueDisabled_;
    // C30 (GAP-023): the mode's intro_category as the game's venue loads,
    // before its world's enter runs worldbase.dta's intro pick, which then
    // sets coop_intro_category INTRO_VENUE for the next song [C data].
    std::string rbIntroCatAtLoad_;
    struct RbDirectedCut {
        float startMs, eventMs;
        const scene::CamShot* shot;
    };
    std::vector<RbDirectedCut> rbDirectedCuts_;
    size_t rbDirectedNext_ = 0;
    // GD09-134 / item 7: worldbase.dta player_failed / player_saved: a
    // BFTB_<I>_FAIL shot as a member fails out, BFTB_<I>_REVIVE (the
    // saviour's instrument) 0.35 s after a save; directed cuts wait while
    // any member is out ($camera.num_players_failed).
    struct RbCamCue {
        float ms;
        std::string cat;
        bool revive;
    };
    std::vector<RbCamCue> rbCamCues_;
    int rbFailedNow_ = 0;
    bool rbDirectedBuilt_ = false;
    float rbShotsT_ = 0;
    const scene::CamShot* rbShot(const std::string& category, const std::function<bool(const scene::CamShot&)>& ok = {});
    const scene::CamShot* rbDirectedShot(const std::string& category);
    const scene::CamShot* rbPickNormal(float t);
    void rbCamshotEnd(const scene::CamShot& shot);
    void rbStartShot(const scene::CamShot* shot, float t);
    void rbResetSongShots();
    std::vector<const scene::CamShot*> rbIntroShots();
    std::string rbVenueLabelText(const scene::BandLabel& l) const;
    void rbShots(float t);
    // GD09-107's measure (counter rb_camsim): the song's camera run on its own clock.
    struct RbCamSim {
        int runs = 0, cuts = 0, disabledPicks = 0, directed = 0, directedOnTime = 0;
        float maxHoldMs = 0, maxPastEndMs = 0, maxDirectedPastEndMs = 0;
    } rbCamSim_;
    int rbCamSimRun();
    // GD09-107 #10: a cut's first frame aimed at the targets' places before
    // the band was posed for the shot? Its frame 0 as drawn against frame 0
    // evaluated two frames later (the targets posed): the largest angle
    // between the two cameras' rotations and the count over 2 degrees.
    const scene::CamShot* rbAimShot_ = nullptr;
    int rbAimFrames_ = 0, rbAimChecks_ = 0, rbAimOff_ = 0;
    bool rbCutInUpdate_ = false;
    float rbAimMaxDeg_ = 0, rbAimMaxPos_ = 0;
    gfx::Camera rbAimCam0_;
    void rbCutAimProbe();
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
        bool framed = false;  // the band shot is picked (updateBackdrop)
        int lightPart = -1;
        bool fixedCam = false;  // D126: the singer / drummer / guitarist camera, not the shot's
        gfx::Camera cam;
        float focus = 0;  // the singer's distance (the depth of field's focus)
        bool noTeleport = false;  // D126: its shot leaves the band at the venue's places
        float reaimMs = -1;       // D126: simMs to aim the camera again (-1: no)
    };
    // Pick: the camera and its shot; Reaim: the same eye, aimed again once the
    // shot's clips have posed the band; Measure: the composition logged.
    enum class BackdropCam { Pick, Reaim, Measure };
    const scene::CamShot* frameBackdropBand(BackdropCam mode = BackdropCam::Pick);
    void forceBackdropShot(const scene::CamShot* shot);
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
    int hdrSurface_ = 0;  // the swapchain's colour space: 0 SDR, 1 scRGB, 2 PQ (RenderDevice::hdrSurface)
    std::string hdrReason_, hdrApplied_;
    std::string hdrStatus();
    std::string savedHdrMode();  // enhanced.json's HDR before the window exists
    std::string screenModeApplied_;
    // Export / Load User Files: the dialogs' answers (queued from SDL's
    // callback) and the last result shown by the panel.
    std::mutex dialogMutex_;
    std::vector<std::pair<std::string, std::string>> dialogResults_;
    std::string userFilesStatus_;
    bool fpsCounter_ = false;
    double fps_ = 0, fpsEma_ = 0;
    uint64_t fpsLastNs_ = 0, fpsWindowNs_ = 0;
    int fpsFrames_ = 0;
    std::string venuePath_;
    // The Beatles (gd09 spec 2-3): the song's world plan and its director.
    std::unique_ptr<p9::Director> p9_;
    const scene::EventTrigger* p9SlotTrig_ = nullptr;  // gd09 C16: the slot trigger fired last
    p9::SongPref p9Pref_;
    std::string p9SongId_;
    bool p9PendingWorld_ = false;
    bool p9Load(const std::string& songId);
    void p9GameOver(bool won);  // C7 (r5 spec 8): game_lost / game_win_camera
    double p9FinaleAt_ = -1;    // game_won_finale's start (song seconds), -1: none
    bool p9OverSent_ = false;   // C8: p9GameOver sent (with or without the UI)
    int p9FinaleStep_ = 0;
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
    Music musicPending_ = Music::None;  // the stream musicLoader_ opens
    int musicPlays_ = 0;                 // streams musicLoader_ handed to the mixer (the walks)
    // GD09-073: each frame's work time (ms) and marks at moments that used
    // to stutter (a preview asked for / playing, the song's start), for the
    // walks' frame_spikes checks (ratios to the frames' median: load on the
    // machine moves both). GD09_FRAMELOG=1 logs the frames after a mark.
    std::vector<float> frameWorkMs_;
    std::vector<std::pair<size_t, std::string>> frameMarks_;
    int frameLogLeft_ = 0;
    void markFrame(const std::string& tag) {
        frameMarks_.push_back({frameWorkMs_.size(), tag});
        if (envOn("GD09_FRAMELOG")) frameLogLeft_ = 240, SDL_Log("frames: mark %s at frame %zu", tag.c_str(), frameWorkMs_.size());
    }
    int frameSpikeRatio(const std::string& spec) const;
    int gpuUploads() const { return (venueCache_ ? venueCache_->uploads() : 0) + (sceneCache_ ? sceneCache_->uploads() : 0); }
    int uploadsAtBegin_ = -1;  // gpuUploads() as the song began
    void warmWorld();
    MusicLoader musicLoader_;
    void pollMusic();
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
    // Development aid: GD09_VIRTUAL_PAD=<vendor>:<product>[:guitar] (hex, e.g.
    // 1430:4748:guitar) plugs in a virtual controller, to test without hardware.
    if (const char* vp = SDL_getenv("GD09_VIRTUAL_PAD")) virtualPad_ = Input::attachVirtualPad(vp);
    inputLog_ = envOn("GD09_INPUTLOG");
    debugHighway_ = envOn("GD09_DEBUG_HIGHWAY");
    debugMenu_ = envOn("GD09_DEBUG_MENU");
    // C35 (GAP-001): a scripted key run (GD09_KEYS: tools/check.sh's boot,
    // fixed key times for the main menu) skips the first-boot dialogs too.
    if (SDL_getenv("GD09_KEYS") && !SDL_getenv("GD09_FIRST_RUN")) SDL_setenv_unsafe("GD09_FIRST_RUN", "0", 1);
    if (!options_.walk.empty()) {
        // C35 (GAP-001): the walks start from a fresh save and expect the main
        // menu after the title; the first-boot dialogs only when asked (GD09_FIRST_RUN=1).
        if (!SDL_getenv("GD09_FIRST_RUN")) SDL_setenv_unsafe("GD09_FIRST_RUN", "0", 1);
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
    // GD09_AUDIO_BACKEND=<id> overrides the audio one (the walks on each).
    latchStartupBackends();
    SDL_Log("backends: graphics %s, audio %s", startupBackends().graphics.c_str(), startupBackends().audio.c_str());
    {
        std::string audio = startupBackends().audio;
        if (const char* b = SDL_getenv("GD09_AUDIO_BACKEND"); b && *b) audio = b;
        audiodev::setBackend(audio);  // every sound's output (audio/audio_device.h)
    }
    SDL_WindowFlags baseFlags = SDL_WINDOW_RESIZABLE;
#ifdef __ANDROID__
    baseFlags |= SDL_WINDOW_FULLSCREEN;
#endif
    // Enhanced > HDR > True HDR: the Vulkan backend's HDR swapchain, asked
    // for when the device starts (Emulated when there is none, and why).
    const bool trueHdr = savedHdrMode() == "true";
    gfx::setHdrRequest(trueHdr);
    // The graphics backends to try, best first (render/core_backend.h, D71):
    // each needs a window made for its API (in the launcher, prepareWindowFor
    // asks it for one), so a backend that cannot start has its window made
    // again for the next (rule 2: never a black screen).
    std::string error, failed;
    bool rendererOk = false;
    for (const gfx::Backend b : gfx::backendsToTry(startupBackends().graphics)) {
        if (window_) {
            SDL_Log("graphics backend: %s: making the window again for %s", failed.c_str(), gfx::backendId(b));
            SDL_DestroyWindow(window_);
        }
        window_ = SDL_CreateWindow(app::kWindowTitle, int(kScreenW), int(kScreenH), baseFlags | gfx::prepareWindowFor(b));
        if (window_) setAppWindowIcon(window_);
        gfx::setRendererBackend(b);
        error.clear();
        rendererOk = window_ && canvas_.init(window_, error);
        if (rendererOk) break;
        failed = gfx::backendId(b);
        SDL_Log("graphics backend: %s did not start (%s)", failed.c_str(), window_ ? error.c_str() : SDL_GetError());
    }
    // C14: ask for the keyboard focus (the launcher makes its window again for
    // Vulkan; a new window need not get it, and then no key reaches the menus).
    if (rendererOk) {
        SDL_RaiseWindow(window_);
        SDL_Log("window: keyboard focus %s at start", SDL_GetKeyboardFocus() == window_ ? "here" : "elsewhere (raise asked)");
    }
    if (!rendererOk) {
        std::fprintf(stderr, "%s: cannot open the window: %s\n", app::kProgram, window_ ? error.c_str() : SDL_GetError());
        SDL_Quit();
        return 2;
    }
    SDL_Log("graphics backend: %s (gd-engine-core)", gfx::backendId(gfx::rendererBackend()));
    hdrSurface_ = canvas_.renderer().device().hdrSurface();
    hdrReason_ = hdrSurface_ ? "" : canvas_.renderer().device().hdrReason();
    if (trueHdr)
        SDL_Log("hdr: %s", hdrSurface_ == 1   ? "scRGB surface (linear, RGBA16F)"
                           : hdrSurface_ == 2 ? "BT.2020 PQ surface"
                                              : ("unavailable (" + hdrReason_ + "), using Emulated").c_str());
    installDesktopEntry();
    // Touch: window-normalised positions to menu units (the 16:9 picture).
    input_.setTouchToMenu([this](float nx, float ny, float& mx, float& my) {
        int ww = 0, wh = 0;
        SDL_GetWindowSize(window_, &ww, &wh);
        windowToMenu(nx * float(ww), ny * float(wh), mx, my);
    });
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
    if (options_.inputCapture) startCapture();
    const std::string path = options_.inputCapture ? std::string() : options_.dataPath.empty() ? loadRememberedPath() : options_.dataPath;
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

    // GD09_PERF=1: a frame-time breakdown every 2 s (docs/renderer.md).
    const bool perf = envOn("GD09_PERF");
    uint64_t perfStart = SDL_GetTicksNS(), perfMaxNs = 0, perfLimitNs = 0;
    int perfFrames = 0;
    if (perf) {
        const gfx::DeviceInfo& di = canvas_.renderer().device().info();
        SDL_Log("perf: %s %s on %s, video driver %s", di.api.c_str(), di.version.c_str(), di.gpu.c_str(), SDL_GetCurrentVideoDriver());
    }
    const int hitchMs = SDL_getenv("GD09_HITCHLOG") ? std::atoi(SDL_getenv("GD09_HITCHLOG")) : 0;
    uint64_t hitchMaxNs = 0;
    int hitches = 0;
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
        if (capture_) frameCapture();
        else if (ui_) frameUi();
        else if (player_) frameSong();
        else if (!data_) frameNeedData();
        else frameList();
        // Without vsync (e.g. SDL_VIDEO_DRIVER=offscreen) keep to about 250
        // frames a second instead of spinning; gd01's frame limiter comes
        // with its renderer.
        const uint64_t spent = SDL_GetTicksNS() - frameStart;
        frameWorkMs_.push_back(float(double(spent) / 1e6));
        if (frameLogLeft_ > 0 && --frameLogLeft_ >= 0)
            SDL_Log("frames: %zu %.2f ms %s%s", frameWorkMs_.size() - 1, double(spent) / 1e6, ui_ ? ui_->currentScreen().c_str() : "-", player_ ? " (song)" : "");
        // Development aid (GD09-034, the load stutter): GD09_HITCHLOG=<ms>
        // logs every frame whose work took longer, with its screen; the
        // longest and the count print at the end.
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

    // Restart Now as a walk's last step: the walk is over (its checks go on
    // in the restarted game's walk, runApp).
    if (walk_ && ui_ && restart_) walk_->poll(*ui_, double(SDL_GetTicksNS()) / 1e6);
    if (hitchMs > 0) SDL_Log("hitches: %d frames over %d ms, longest %.1f ms", hitches, hitchMs, double(hitchMaxNs) / 1e6);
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
    seats_.clear(), hud_.reset(), track_.reset(), track2_.reset(), rbTrack_.reset(), rbHud_.reset();
    vocalView_.release();  // its GPU buffers go before the cache (C10)
    sceneCache_.reset();
    milos_.reset();
    menuMovie_.close();  // its textures go before the device
    texMovie_.close();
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
        SDL_Log("archive: %d files in %d parts (%s)", int(data->fileCount()), int(data->archivePartCount()),
                data->description().c_str());
        Rules rules = loadRules(*data);
        std::vector<SongInfo> songs = loadSongs(*data);
        if (songs.empty()) throw std::runtime_error("No songs found in " + path);
        unloadVenue();
        dropGameParsers();
        ui_.reset();
        seats_.clear(), hud_.reset(), track_.reset(), track2_.reset(), rbTrack_.reset(), rbHud_.reset();
        vocalView_.release();
        sceneCache_.reset(), milos_.reset();
        trackTried_ = false;
        synth_.reset();
        musicLoader_.cancel(), musicLoader_.join(), musicPending_ = Music::None;
        data_ = std::move(data), rules_ = rules, songs_ = std::move(songs);
        // Additive songs (GDALL-042): open the discs the launcher shared and
        // append a SongInfo per foreign song (the custom-songs overlay lists
        // them; --extra-disc on its own also makes them playable by id).
        foreignLib_ = {};
        for (SongInfo& fs : openForeignSongs(options_.extraDiscs, foreignLib_)) songs_.push_back(std::move(fs));
        if (!foreignLib_.discs.empty())
            SDL_Log("additive songs: %zu shared disc(s), %zu songs total", foreignLib_.discs.size(), songs_.size());
        // GD09_DUMP_SONGS=1: list every song id (and the additive ones' source),
        // for scripting --song and checking the additive catalogue.
        if (SDL_getenv("GD09_DUMP_SONGS"))
            for (const SongInfo& s : songs_)
                SDL_Log("song: %s%s%s - %s", s.id.c_str(), s.foreign() ? " [" : "", s.foreign() ? (s.foreignLabel + "]").c_str() : "",
                        s.name.c_str());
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

// GH2's front end: the boot splashes and the intro (unless GD09_SKIP_BOOT=1
// or GD09_SCREEN=<screen>, which opens that screen), then the menus.
void App::startUi() {
    if (walk_) prepareWalkDirs();
    loadEnhanced();
    // A save folder of its own (the walk test, development) holds controllers.json too.
    if (const char* d = SDL_getenv("GD09_SAVE_DIR"); d && *d) {
        std::string dir = d;
        if (dir.back() != '/' && dir.back() != '\\') dir += '/';
        input_.setSaveDir(dir);
    }
    auto ui = std::make_unique<ui::UiManager>(*data_, canvas_, *this, input_);
    std::string error;
    if (!ui->init(error)) {
        SDL_Log("Rock Band's menus could not start (%s); showing the debug song list", error.c_str());
        message_ = error;
        return;
    }
    ui_ = std::move(ui);
    applyEnhanced();  // the menus' own (Sharper Text and Sprites) now that they exist
    ui_->applyOptions();
    makeGameParsers();
    const char* keys = SDL_getenv("GD09_KEYS");
    menuKeys_ = MenuKeys(keys ? keys : "");
    if (!menuKeys_.valid()) SDL_Log("GD09_KEYS: some menu items were not understood and are ignored");
    std::string screen = SDL_getenv("GD09_SCREEN") ? SDL_getenv("GD09_SCREEN") : "";
    if (screen.empty()) screen = options_.startScreen;  // Restart Now: back on Enhanced Options
    if (walk_) screen = walk_->startScreen();
    const bool skip = envOn("GD09_SKIP_BOOT") || !screen.empty();
    if (envOn("GD09_SKIP_BOOT") && screen.empty()) screen = "splash_screen";
    // Enhanced > Skip Intro (W12F-15, #169): no boot splashes, and the boot's
    // intro movie (rb_cinematic.bik on intro_movie_screen) is not played (playMovie): the
    // screen goes on to the title at once.
    skipBootIntro_ = enhancedValue("skip_intro") == "on";
    if (skipBootIntro_ && !skip) SDL_Log("skip intro: the boot splashes skipped");
    ui_->start(skip || skipBootIntro_, screen);
    loadBackdrop();  // Enhanced Options' backdrop, ready before the menus show
    uiStartMs_ = double(SDL_GetTicksNS()) / 1e6;
}

bool App::loadSong(const SongInfo& info, int difficulty, bool autoplay, float band, float guitar, bool fastIntro) {
    ++songLoads_;
    endSong();
    stopMusic();
    // A3-012: a new song starts full screen (the tutorial scripts set the TV
    // frames after the load); a lesson's next song (loaded from the tutorial's
    // main screen) keeps the trackpanel triggers already fired.
    tutorial_tv::reset();
    {
        const std::string scr = ui_ ? ui_->currentScreen() : std::string();
        const bool nextLesson = scr.rfind("tutorials_", 0) == 0 && scr.find("_main_screen") != std::string::npos;
        if (!nextLesson) tutorial_tv::firedTriggers().clear(), tutorial_tv::pendingTriggers().clear();
    }
    mixer_.setVolumeDb(0);
    try {
        // Additive songs: a foreign song's chart (its guitar part) comes from
        // its own game's gd-engine-core reader, not Rock Band's songs archive.
        song_ = std::make_unique<Song>(info.foreign() ? loadForeignChart(foreignLib_, info) : loadChart(*data_, info, rules_));
        if (venue_) song_->useVideoVenueTrack(venues::isVideo(venue_->name()));
        difficulty_ = std::clamp(difficulty, 0, kDifficultyCount - 1);
        // Without the menus: GD09_MODE (with the menus gameLoad set the mode).
        if (!ui_) {
            mode_ = devMode();
            difficulties_ = {difficulty_, difficulty_};
            if (const char* d2 = SDL_getenv("GD09_DIFF2")) difficulties_[1] = std::clamp(std::atoi(d2), 0, kDifficultyCount - 1);
            parts_ = {"guitar", "guitar"};
            if (!options_.part.empty()) parts_[0] = options_.part;
            // --part guitar,bass,drum,vocals: a band, one player per part (the others autoplay).
            rbBandSetup_.clear();
            if (parts_[0].find(',') != std::string::npos) {
                std::string rest = parts_[0];
                parts_[0] = rest.substr(0, rest.find(','));
                rest = rest.substr(rest.find(',') + 1);
                for (int pad = 1; !rest.empty() && pad < 4; ++pad) {
                    const size_t c = rest.find(',');
                    rbBandSetup_.push_back({rest.substr(0, c), difficulty_, pad});
                    rest = c == std::string::npos ? std::string() : rest.substr(c + 1);
                }
            }
            if (mode_ == DevMode::Coop) {
                // The second instrument the song has (song_provider get_instrument 1).
                const SongAudio& a = info.coopAudio ? *info.coopAudio : info.audio;
                parts_[1] = a.tracks.count("bass") ? "bass" : a.tracks.count("rhythm") ? "rhythm" : "guitar";
                if (const char* ps = SDL_getenv("GD09_PARTS")) {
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
        // A foreign song's audio is on its own disc, decoded by its reader and
        // wrapped as an AudioSource; a native song's is the disc's own mogg.
        if (info.foreign()) {
            pendingStream_ = loadForeignAudio(foreignLib_, info);
            if (!pendingStream_) throw std::runtime_error("foreign song audio could not be opened");
        } else {
            pendingStream_ = openSongMogg(data_->read(audio.moggPath), int(audio.pans.size()), info.id);
        }
        // Face-off players own the face-off sections' gems: the parser fills
        // player_mask only with separate_parts and two players (0x823450B0)
        // [C]; the others play every gem.
        const bool faceOff = mode_ == DevMode::FaceOff;
        // One player plays the guitar, except in practice (practice_selpart: the guitar or the bass).
        // Rock Band: the player's instrument (the slot's track type) [C data].
        Part part0 = partFor(*song_, parts_[0], coopBlock);
        // Vocals (wave 02): the vocal judge (VocalPlayer) on PART VOCALS, the
        // voice from the microphone (or GD09_VOCALS_FILE); player_ plays the
        // empty gem chart and carries the judge's numbers.
        if (part0 == Part::Vocals && song_->vocals.empty()) part0 = Part::Guitar;
        {
            static const bool forceHarm = SDL_getenv("GD09_HARMONY") != nullptr;
            harmony_ = part0 == Part::Vocals && song_->harmonyParts > 1 && (parts_[0] == "harmony" || parts_[0] == "harmonies" || forceHarm);
            if (harmony_) SDL_Log("vocals: the harmonies, %d parts", song_->harmonyParts);
        }
        parts_[0] = part0 == Part::Drums ? "drum" : part0 == Part::Bass ? "bass" : part0 == Part::Vocals ? "vocals" : "guitar";
        // The drums, wave 02 (controls B1): the drum chart keeps its native
        // lanes (0 kick, 1 red, 2 yellow, 3 blue, 4 green) and is split so
        // every pad of a chord is its own gem; a drum Player feeds its pad /
        // kick strikes to the faithful DrumPlayer (Player::drumStrike /
        // setDrumMode) rather than permuting the lanes onto the guitar frets
        // and judging with the joypad watcher (the old fret-collapse path).
        bool anyDrums = part0 == Part::Drums;
        for (const auto& m : rbBandSetup_) anyDrums |= m.part == "drum" || m.part == "drums";
        if (anyDrums)
            for (Chart& c : song_->charts[size_t(Part::Drums)]) {
                for (Gem& g : c.gems) g.hopo = false;  // drums have no hammer-ons
                splitDrumChords(c);  // a gem per pad (wave 02); DrumPlayer judges native lanes
            }
        const Part part1 = partFor(*song_, parts_[1], coop);
        // Two players never fail on their own meters: competitive modes
        // cannot fail, a co-op player cannot end the game (0x822C6B98); the
        // co-op band's meter does (game/band_performer.h) [C].
        // Enhanced Options > No Fail Mode (as --no-fail).
        // A band's players fail out and are saved by the band (updateSeats), never alone.
        const bool noFail = options_.noFail || enhancedValue("no_fail") == "on" || autoplay || mode_ != DevMode::Single || !rbBandSetup_.empty();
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
        player_.reset();  // its rules change below
        partRules_[0] = rulesFor(part0);
        player_ = std::make_unique<Player>(*song_, part0, static_cast<Difficulty>(difficulties_[0]), partRules_[0],
                                           part0 == Part::Drums ? ControllerMode::Joypad : two ? modeOfPad(pads_[0]) : input_.lastMode(), noFail,
                                           faceOff ? 0 : -1, config);
        player_->setCalibrationMs(calibrationMs());
        player_->setDrumMode(part0 == Part::Drums);
        player_->setBigNotes(song_->bigNotes[size_t(part0)]);
        if (part0 == Part::Bass) player_->setBassRanges(song_->bassRanges);
        player_->setForgivingHopos(enhancedValue("hopo_mode") == "forgiving");
        player_->setEasyChords(enhancedValue("easy_chords") == "on" && part0 != Part::Drums);  // guitar and bass only
        bot_ = autoplay ? std::make_unique<Autoplay>(player_->chart(), faceOff ? 0 : -1, true, player_->drumMode()) : nullptr;
        vocal_.reset(), mic_.reset();
        rbBonus_ = part0 != Part::Vocals ? std::make_unique<RbBonus>(*song_, part0, static_cast<Difficulty>(difficulties_[0]), rules_) : nullptr;
        // Audit 3 A2: no coda in practice (the ending is the game's); A5:
        // the score freezes at the [coda], the lanes are free strikes.
        if (rbBonus_ && rbBonus_->hasCoda() && !RbBonus::breLegacy() && mode_ != DevMode::Practice)
            player_->setCoda(rbBonus_->codaStartMs(), rbBonus_->codaLanesEndMs());
        seats_.clear();
        vocalRating_ = 0.5f, vocalRatingName_ = nullptr, vocalRatingMs_ = -1e9f, vocalPhrasesHit_ = 0;
        if (part0 == Part::Vocals) {
            vocal_ = std::make_unique<VocalPlayer>(*song_, static_cast<Difficulty>(difficulties_[0]), rules_);
            vocal_->setDrainMs(overdriveDrainMs());
            if (!autoplay || SDL_getenv("GD09_VOCALS_FILE")) {
                mic_ = std::make_unique<VocalInput>();
                std::string err;
                const std::string micDev = input_.micDevice(0);  // Gamepad menu > Vocals > Mic selection
                if (mic_->open(!micDev.empty() || startupAudioBackend() != "miniaudio" ? "sdl3" : "miniaudio", err, micDev))
                    SDL_Log("vocals: the voice from %s", mic_->name().c_str());
                else
                    SDL_Log("vocals: no microphone (%s): the judge hears silence", err.c_str()), mic_.reset();
            }
            SDL_Log("vocals: %d phrases, %d notes", vocal_->phrases(), int(song_->vocals.notes.size()));
            if (SDL_getenv("GD09_VOCALLOG"))
                for (size_t i = 0; i < 4 && i < song_->vocals.phrases.size(); ++i) {
                    const VocalPhrase& ph = song_->vocals.phrases[i];
                    SDL_Log("phrase %d: %.0f..%.0f notes %d..%d first note %.0f", int(i), double(ph.startMs), double(ph.endMs), ph.firstNote, ph.lastNote,
                            ph.firstNote >= 0 ? double(song_->vocals.notes[size_t(ph.firstNote)].ms) : -1.0);
                }
        }
        player2_.reset(), bot2_.reset(), coopBand_.reset();
        if (!rbBandSetup_.empty()) makeSeats(autoplay);
        sharedMeter_ = {};
        guitarHeard_ = true;
        activeGem_ = 0, activePlayers_ = 0;
        if (two) {
            partRules_[1] = rulesFor(part1);
            player2_ = std::make_unique<Player>(*song_, part1, static_cast<Difficulty>(difficulties_[1]), partRules_[1], autoplay || !ui_ ? ControllerMode::Guitar : modeOfPad(pads_[1]),
                                                true, faceOff ? 1 : -1, config);
            player2_->setNumber(1);
            player2_->setCalibrationMs(calibrationMs());
            player2_->setBigNotes(song_->bigNotes[size_t(part1)]);
            if (part1 == Part::Bass) player2_->setBassRanges(song_->bassRanges);
            player2_->setForgivingHopos(enhancedValue("hopo_mode") == "forgiving");
            player2_->setEasyChords(enhancedValue("easy_chords") == "on" && part1 != Part::Drums);  // guitar and bass only
            // Without the menus the second player always autoplays.
            if (autoplay || !ui_) bot2_ = std::make_unique<Autoplay>(player2_->chart(), faceOff ? 1 : -1, true, player2_->drumMode());
            normaliseScores(*player_, *player2_);
            if (coop) {
                // The band (0x822C9E80): its crowd at the harder difficulty,
                // the easier player's targets mapped onto it; one meter.
                coopBand_ = std::make_unique<BandPerformer>(*song_, rules_, static_cast<Difficulty>(difficulties_[0]),
                                                            static_cast<Difficulty>(difficulties_[1]), info.id);
                linkCoop(*player_, *player2_, *coopBand_, sharedMeter_);
            }
        }
        failAtMs_ = SDL_getenv("GD09_FAIL_AT") ? float(std::atof(SDL_getenv("GD09_FAIL_AT"))) : 1e30f;
        // Development aid: GD09_END_AT=<song ms> ends (wins) the song early.
        if (const char* e = SDL_getenv("GD09_END_AT")) song_->endMs = std::min(song_->endMs, float(std::atof(e)));
        if (walk_) {
            song_->endMs = std::min(song_->endMs, walk_->songEndMs());
            failAtMs_ = std::min(failAtMs_, walk_->songFailMs());
        }
        failTicks_ = 0;
        exploded_ = false;
        setupPractice();
        loadGameParsers(info, audio);
        // Development aid: GD09_LEFTY=1 (player 1), 2 (player 2) or 12 (both)
        // turns on the lefty flip (the options' lefty in the menus).
        if (const char* l = SDL_getenv("GD09_LEFTY")) input_.setLefty(SDL_strchr(l, '1') != nullptr, SDL_strchr(l, '2') != nullptr);
        // GD09_KEYS: with the menus, only its "s<song ms>:" items play in the song.
        const char* k = SDL_getenv("GD09_KEYS");
        keys_ = KeyScript(walk_ && !walk_->songKeys().empty() ? walk_->songKeys() : ui_ ? MenuKeys::songItems(k ? k : "") : (k ? k : ""));
        if (!keys_.valid()) SDL_Log("GD09_KEYS: some items were not understood and are ignored");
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
    p9OverSent_ = false;
    rbShotSpans_.clear(), rbIntroChain_.clear(), rbIntroStartMs_ = 0;
    rbEndChain_.clear(), rbEndChainIx_ = 0, rbEndChainMs_ = -1;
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
    // tier, GD09_VENUE overrides); with them world_panel loads it (worldLoad).
    if ((p9PendingWorld_ || (!ui_ && !SDL_getenv("GD09_P9WORLD_LEGACY") && !p9::songMiloPath(*data_, info.id).empty())) && !debugHighway_) {
        p9PendingWorld_ = false;
        p9Load(info.id);
    } else if (!ui_ && !debugHighway_) {
        const std::string v = venues::fromEnv().empty() ? venues::forSong(*data_, info) : venues::fromEnv();
        const VenueVariant var = mode_ == DevMode::FaceOff || mode_ == DevMode::ProFaceOff ? VenueVariant::Mp
                                 : mode_ == DevMode::Coop                          ? VenueVariant::Coop
                                                                                   : VenueVariant::Single;
        loadVenue(v, var);
    }
    if (!band_ && song_ && info_) startBand(*info_, *song_);
    warmWorld();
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

void App::loadGameParsers(const SongInfo& info, const SongAudio& audio) {
    if (!ui_ || !song_) return;
    try {
        // Additive songs: a foreign song's performance MIDI (band/venue tracks)
        // lives on its own disc; GH1/GH2 share Rock Band's band/venue track
        // layout, so the band animates for a foreign song as for a native one.
        const Bytes midiBytes = info.foreign() ? loadForeignMidi(foreignLib_, info) : data_->read(audio.midiPath);
        if (midiBytes.empty()) return;
        const MidiFile midi = parseMidi(midiBytes);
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
    warmWorld();  // anything loaded since the song's load (a venue world_panel loaded after it)
    markFrame("song_begin");
    uploadsAtBegin_ = gpuUploads();
    // GamePanel's start (0x822CCA60): the intro clock from the INTRO shot's
    // length (CamShot +0xf0 = every keyframe's duration + blend, frames at
    // 30 a second, 0x82226630) [C].
    double startMs = kTrackExtendMs;
    if (!fastIntro_ && director_) {
        const scene::CamShot* shot = nullptr;
        if (!rbShots_.empty() && !SDL_getenv("GD09_INTRO_LEGACY")) {
            // RB's intro: the chain (next_shot), the song clock at minus its
            // duration_seconds (game.dta pick_intro set_intro_real_time):
            // per shot its frames / 30 + 0.0425, and its next shot's
            // (BandCamShot 0x822D6560) [C]. GD09-098: the port ran the first
            // shot's 20 frames (0.67 s), then cut to the VENUE track's shots.
            // The world enter's pick when the world drew before the song began
            // (drawWorld), else now.
            const std::vector<const scene::CamShot*> chain = rbIntroChain_.empty() ? rbIntroShots() : rbIntroChain_;
            if (!chain.empty()) {
                double secs = 0;
                std::string names;
                for (const scene::CamShot* c : chain) secs += c->lengthFrames() / 30.0 + 0.0425, names += " " + c->name;
                if (SDL_getenv("GD09_INTRO_FIRST_ONLY")) secs = chain.front()->lengthFrames() / 30.0;  // the old length (check)
                SDL_Log("intro chain:%s, %.3f s", names.c_str(), secs);
                rbIntroChain_ = chain;
                startMs = std::min(-secs * 1000.0, 0.0);
                rbIntroStartMs_ = startMs;
            }
        } else {
            shot = director_->drawShot({encoreFx_ ? "INTRO_ENCORE" : "INTRO"});
            // RB: the shot of the category itself (rbShot) [I].
            if (!shot && !rbShots_.empty())
                if ((shot = rbShot("INTRO"))) director_->forceShot(shot);
        }
        if (shot) startMs = std::min(-double(shot->lengthFrames()) / 30.0 * 1000.0, 0.0);
    }
    rbResetSongShots();
    // Practice (0x00106840): the clock starts at the practice start (no
    // intro: skip_intro, the track already out).
    const bool practice = mode_ == DevMode::Practice;
    if (practice) startMs = practiceStartMs_;
    leadInMs_ = std::max(0.0, -startMs);
    extendAtMs_ = float(std::max(startMs, kTrackExtendMs));
    if (skipIntro_) extendAtMs_ = float(startMs) - 10000.0f;
    extendSent_ = skipIntro_;
    rbExtendMs_ = skipIntro_ || practice ? float(startMs) : float(std::max(startMs, 0.0));
    tutEvent_ = 0, tutEventMs_ = -1e30f;
    if (rbHud_) rbHud_->reset(rbExtendMs_, song_ ? &song_->tempo : nullptr);  // track_panel.dta on_reset / on_extend (intro.trig)
    controllersLive_ = false;
    heldBeforeLive_ = {};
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
    // The intro chain from the clock's start (its shots' frames count from it).
    if (!rbIntroChain_.empty() && director_ && !fastIntro_ && !practice) director_->playSequence(rbIntroChain_);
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
    // One player on another instrument than the guitar: its channels are the player's track.
    const bool ownPart = !player2_ && parts_[0] != "guitar";
    mixer_.setBackgroundDb(practice ? practiceBackgroundDb() : 0.0f);
    mixer_.play(std::move(pendingStream_),
                mixerTracks(audio, player2_ ? &parts_ : practice || ownPart ? &practicePart : nullptr), leadInMs_);
    mixer_.setSpeed(float(speed));
    mixer_.setClock(speed, std::max(0.0, startMs));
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
    if (!ui_ && world_) {
        world_->start(mode_ != DevMode::Single);
        // start_visibility.trig (the world's start) hides every intro_<part>.grp;
        // the intro shot, already running here, shows its own again.
        if (director_) director_->reapplyShowLists();
    }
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
        track_.reset(), track2_.reset(), hud_.reset();
        // Rock Band: its own track (trackpanel.milo / tracksystem.milo), the
        // debug HUD's text over it until RB's HUD is drawn (M4) [I].
        try {
            auto rb = std::make_unique<RbTrackView>();
            rb->load(*data_, *milos_, "guitar");
            rbTrack_ = std::move(rb);
            try {
                auto hud = std::make_unique<RbHudView>();
                hud->load(*data_, *milos_);
                rbHud_ = std::move(hud);
            } catch (const std::exception& ex3) {
                SDL_Log("RB's HUD could not be loaded (%s)", ex3.what());
            }
            SDL_Log("RB's track loaded in %.0f ms", double(SDL_GetTicksNS() - start) / 1e6);
            return false;
        } catch (const std::exception& ex2) {
            SDL_Log("RB's track could not be loaded (%s); using the debug highway", ex2.what());
        }
        seats_.clear(), rbTrack_.reset(), rbHud_.reset(), vocalView_.release(), sceneCache_.reset(), milos_.reset();
        return false;
    }
    SDL_Log("track and HUD loaded in %.0f ms", double(SDL_GetTicksNS() - start) / 1e6);
    return true;
}

void App::endSong() {
    if (!player_) return;
    // RB: the outro's screen change (ui/game.dta game_outro) must come even
    // when the song closes before the outro delay ran out.
    if ((wonSent_ || lostSent_) && !outroSent_ && ui_) {
        outroSent_ = true;
        ui_->gameEvent("game_outro_complete");
        ui_->gameEvent("game_outro");
    }
    input_.setTouchLanes(0, {}), input_.setTouchLanes(1, {});  // no lanes for the fingers until the next song
    if (SDL_getenv("GD09_BANDCHECK"))  // r68 A1: the hair's steps against the world's pictures
        SDL_Log("world pictures: %d drawn, %d shown again", canvas_.renderer().post().worldDraws(), canvas_.renderer().post().worldHolds());
    SDL_Log("%s: score %d, %d/%d notes, longest streak %d (top multiplier %dx, bass super streaks %d)%s (audio underruns: %lld frames)", info_->id.c_str(),
            player_->score(), player_->notesHit(), player_->countedGems(), player_->longestStreak(),
            partRules_[0].multiplierForStreak(player_->longestStreak()), RbTrackView::fxStats().superStreaks, player_->failed() ? ", failed" : "",
            static_cast<long long>(mixer_.underruns()));
    for (int i = 0; i < 2; ++i) {
        const Player* p = i == 0 ? player_.get() : player2_.get();
        SongResult& res = lastResult_[size_t(i)];
        res = {};
        if (!p) continue;
        res.valid = true, res.failed = p->failed(), res.score = p->score(), res.notesHit = p->notesHit();
        res.gems = p->countedGems(), res.longestStreak = p->longestStreak(), res.stars = rbStars(p);
        // lose.dta's "{percent_complete}% complete" asks after the song closed.
        const float at = failMs_ > -1e8f ? failMs_ : lastT_;
        res.percentComplete = song_ && song_->endMs > 0 ? std::clamp(int(at * 100.0f / song_->endMs), 0, 100) : 0;
        if (i == 0 && rbBonus_) res.soloPct = rbBonus_->soloPercentage();
    }
    if (player2_)
        SDL_Log("player 2: score %d, %d/%d notes, longest streak %d", player2_->score(), player2_->notesHit(),
                player2_->countedGems(), player2_->longestStreak());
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
    // C14: the keyboard focus, in the log (the launcher keeps it per game):
    // a window without it gets no key at all ("nothing moves").
    if (e.type == SDL_EVENT_WINDOW_FOCUS_GAINED || e.type == SDL_EVENT_WINDOW_FOCUS_LOST)
        SDL_Log("window: keyboard focus %s", e.type == SDL_EVENT_WINDOW_FOCUS_GAINED ? "gained" : "lost");
    if (capture_) {
        if (e.type == SDL_EVENT_KEY_DOWN && e.key.key == SDLK_ESCAPE) {
            running_ = false;
            return;
        }
        actions_.clear();
        input_.setInGame(true), input_.setOnePlayerSong(true);  // what a one-player song gets
        input_.handle(e, actions_);
        for (const InputEvent& a : actions_) {
            if (!a.down) continue;
            if (a.action == Action::Strum) ++captureCounts_[0];
            else if (isFret(a.action)) ++captureCounts_[size_t(1 + fretOf(a.action))];
            else if (a.action == Action::Whammy) ++captureCounts_[6];
            else if (a.action == Action::StarPower) ++captureCounts_[7];
        }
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
        // C14: the pointer over the window is enough to hover: on Wayland a
        // window the launcher made again (for Vulkan) can be under the pointer
        // without the keyboard focus, and hovering did nothing there.
        if (!click && !(SDL_GetWindowFlags(window_) & (SDL_WINDOW_INPUT_FOCUS | SDL_WINDOW_MOUSE_FOCUS))) return;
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
        // gd01's: Escape (Back) three times in a row on the main menu quits
        // (universal-behaviors.md). RB's main menu goes back to the title
        // (splash_screen): the presses in a row that began on the main menu
        // go on counting there (GD09-033).
        if (a.down) {
            const std::string& sc = ui_->currentScreen();
            const bool counts = sc == "main_screen" || (sc == "splash_screen" && escapes_ > 0);
            escapes_ = a.action == Action::Back && counts ? escapes_ + 1 : 0;
        }
        if (escapes_ >= 3) {
            running_ = false;
            return;
        }
        if (player_ && begun_ && !paused_ && !(controllerOff_[0] && !SDL_getenv("GD09_TUTPANELS_LEGACY"))) playerAction(a);
        if (a.player >= 0 && a.player < 2) {
            unsigned& f = padFrets_[size_t(a.player)];
            if (isFret(a.action)) f = a.down ? f | (1u << fretOf(a.action)) : f & ~(1u << fretOf(a.action));
            if (a.action == Action::Strum && a.down) ++padStrums_[size_t(a.player)];
        }
        // One player in a song: every device plays it (playerFor) and every
        // device's Start pauses it, as gd02's (GD09-050: the keyboard, player
        // 2 beside a guitar left plugged in, could not pause).
        InputEvent ev = a;
        if (player_ && !player2_ && seats_.size() <= 1) ev.player = 0;  // a song (also paused)
        // In a song Back (Esc, a joypad's B) pauses like Start, as in gd01:
        // game_screen pauses on kPad_Start only.
        // A3-012: not in RB2's tutorials (allow_back FALSE; only Start pauses).
        static const bool tutBackLegacy = SDL_getenv("GD09_TUTPANELS_LEGACY") != nullptr;
        if (ev.action == Action::Back && input_.inGame() && (tutBackLegacy || ui_->currentScreen().rfind("tutorials_", 0) != 0)) {
            ev.action = Action::Start;
            ui_->action(ev);
            return;
        }
        ui_->action(ev);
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
    if (!seats_.empty()) return pad == pads_[0] ? player_.get() : seatPlayer(pad);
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
    for (RbSeat& st : seats_)
        if (st.vocal && st.player.get() == p) {
            return;  // the singer deploys by singing (screamPoll) [C]
        }
    if (vocal_ && p == player_.get()) {
        // The singer deploys by singing loud in a freestyle section (VocalPlayer screamPoll, RB 0x82458F70) [C]: no button.
        return;
    }
    p->update(t);
    // Rock Band's drums (controls B1): the pads / kick feed the faithful
    // DrumPlayer (lanes 0 kick .. 4 green), not the guitar frets / strum. The
    // input layer still delivers a drum kit's pads as frets (kick = fret 4,
    // green = fret 0, red / yellow / blue = frets 1..3); map each to its drum
    // lane. Pads are momentary, so only the down edge is a strike.
    if (p->drumMode()) {
        if (isFret(a.action) && a.down) {
            static constexpr int kFretToLane[5] = {4, 1, 2, 3, 0};  // green, red, yellow, blue, kick
            const int lane = kFretToLane[fretOf(a.action)];
            if (rbBonus_ && p == player_.get()) rbBonus_->codaStrike(lane, t);  // Big Rock Ending / fill count
            p->drumStrike(lane, t);
        }
        return;
    }
    // One player, every device (D35): a press of another kind of device
    // (a gamepad after the keyboard worked the menus) switches the watcher.
    if (a.down && (isFret(a.action) || a.action == Action::Strum) && !player2_ && seats_.size() <= 1 && a.mode != p->controllerMode())
        p->setControllerMode(a.mode);
    // Audit 3 A4: a guitar's coda lane is the fret strummed (each held fret
    // on a strum); GD09_BRE_LEGACY=1: any fret press.
    if (rbBonus_ && p == player_.get() && RbBonus::breLegacy() && isFret(a.action) && a.down) rbBonus_->codaStrike(fretOf(a.action), t);
    if (rbBonus_ && p == player_.get() && !RbBonus::breLegacy() && a.action == Action::Strum && a.down && rbBonus_->inCodaLanes(t))
        for (int f = 0; f < 5; ++f)
            if (p->heldFrets() & (1u << f)) rbBonus_->codaStrike(f, t);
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

// The instrument of local player `pad` (RB's kController*): GD09_INSTRUMENT
// (a list per player: guitar, bass, drum, vocals) first, then the
// player's GAMEPADS choice (Enhanced "instrument_p<n>"), then the device:
// a drum kit (its name says drum) plays the drums [I: the port's
// detection; RB asks the controller's type].
bool App::padIsGamepad(int pad) {
    if (const char* e = SDL_getenv("GD09_INSTRUMENT")) {
        std::string v = e;
        for (int i = 0; i < pad && !v.empty(); ++i) {
            const size_t c = v.find(',');
            v = c == std::string::npos ? std::string() : v.substr(c + 1);
        }
        return v.substr(0, v.find(',')) == "gamepad";
    }
    if (controllerType(pad) != 1) return false;
    for (const Input::Device& d : input_.devices())
        if (d.player == pad) return input_.instrument(d.id) == Input::Instrument::Gamepad;
    return false;
}

int App::controllerType(int pad) {
    auto typeOf = [](const std::string& v) {
        if (v == "drum" || v == "drums") return 0;
        if (v == "vocals" || v == "mic") return 2;
        if (v == "guitar" || v == "bass") return 1;
        return -1;
    };
    if (const char* e = SDL_getenv("GD09_INSTRUMENT")) {
        std::string v = e;
        for (int i = 0; i < pad && !v.empty(); ++i) {
            const size_t c = v.find(',');
            v = c == std::string::npos ? std::string() : v.substr(c + 1);
        }
        v = v.substr(0, v.find(','));
        if (const int t = typeOf(v); t >= 0) return t;
    }
    if (const int t = typeOf(enhancedValue("instrument_p" + std::to_string(pad + 1))); t >= 0) return t;
    for (const Input::Device& d : input_.devices()) {
        if (d.player != pad) continue;
        // GAMEPADS' instrument (Drums, Vocals) for the player's device.
        const Input::Instrument inst = input_.instrument(d.id);
        if (inst == Input::Instrument::Drums) return 0;
        if (inst == Input::Instrument::Vocals) return 2;
        std::string n = d.name;
        for (char& c : n) c = char(std::tolower(static_cast<unsigned char>(c)));
        if (n.find("drum") != std::string::npos) return 0;
        if (n.find("microphone") != std::string::npos || n.find("singstar") != std::string::npos) return 2;  // a mic sings
    }
    return 1;
}

// ---- Rock Band's band (wave 02) ----------------------------------------
// Players 2..4 (GameSetup::rbBand, or --part a,b,c,d): each its part's
// judge (the gem Player, or the vocal judge carried by an empty-chart
// Player), RB's track for its instrument, its bonuses. A player whose pad
// has no controller autoplays (a development aid for --part lists) [I].
void App::makeSeats(bool autoplay) {
    seats_.clear();
    unison_.clear(), bandNotices_.clear();
    unisonBonuses_ = saves_ = 0;
    player0Out_ = false;
    fails_ = {}, outMs_ = {};
    bool haveVocals = vocal_ != nullptr;
    for (const GameSetup::RbMember& m : rbBandSetup_) {
        RbSeat st;
        st.pad = m.pad, st.difficulty = std::clamp(m.difficulty, 0, kDifficultyCount - 1);
        Part part = partFor(*song_, m.part == "drums" ? "drum" : m.part, false);
        if (part == Part::Vocals && (song_->vocals.empty() || haveVocals)) part = Part::Guitar;
        if (part == Part::Vocals) haveVocals = true;
        st.harmony = part == Part::Vocals && m.part == "harmony";
        st.part = part == Part::Drums ? "drum" : part == Part::Bass ? "bass" : part == Part::Vocals ? "vocals" : "guitar";
        st.rules = std::make_unique<Rules>(rulesFor(part));
        const Rules& r = *st.rules;
        st.player = std::make_unique<Player>(*song_, part, static_cast<Difficulty>(st.difficulty), r,
                                             part == Part::Drums ? ControllerMode::Joypad : ControllerMode::Guitar, true, -1, nullptr);
        st.player->setNumber(int(seats_.size()) + 1);
        st.player->setDrumMode(part == Part::Drums);
        st.player->setCalibrationMs(calibrationMs());
        const bool bot = autoplay || !input_.padConnected(m.pad);
        if (part == Part::Vocals) {
            st.vocal = std::make_unique<VocalPlayer>(*song_, static_cast<Difficulty>(st.difficulty), rules_);
            st.vocal->setDrainMs(overdriveDrainMs());
            if (!bot) {
                st.mic = std::make_unique<VocalInput>();
                std::string err;
                if (!st.mic->open("sdl3", err, input_.micDevice(m.pad))) st.mic.reset();
            }
        } else {
            if (bot) st.bot = std::make_unique<Autoplay>(st.player->chart(), -1, true, st.player->drumMode());
            st.bonus = std::make_unique<RbBonus>(*song_, part, static_cast<Difficulty>(st.difficulty), rules_);
            if (st.bonus->hasCoda() && !RbBonus::breLegacy() && mode_ != DevMode::Practice)
                st.player->setCoda(st.bonus->codaStartMs(), st.bonus->codaLanesEndMs());
        }
        if (bot && part == Part::Vocals) st.loud = -2;  // the autoplay sings (updateSeats)
        SDL_Log("band: player %d plays %s (%s)%s", int(seats_.size()) + 2, st.part.c_str(), difficultyName(static_cast<Difficulty>(st.difficulty)),
                bot ? ", autoplay" : "");
        seats_.push_back(std::move(st));
    }
    // Unison: an Overdrive phrase every instrument player has (the same start).
    std::vector<const Chart*> charts;
    if (!vocal_) charts.push_back(&player_->chart());
    for (const RbSeat& st : seats_)
        if (!st.vocal) charts.push_back(&st.player->chart());
    if (charts.size() > 1)
        for (const Chart* c : charts)
            for (const StarPhrase& ph : c->phrases) ++unison_[ph.startTick].second;
}

Player* App::seatPlayer(int pad) {
    for (RbSeat& st : seats_)
        if (st.pad == pad) return st.player.get();
    return nullptr;
}

void App::updateSeats(float t, bool over, const std::vector<PlayerEvent>& events0) {
    const int players = 1 + int(seats_.size());
    // Unison and saves from every player's events.
    auto phraseCaptured = [&](const Player& p, const PlayerEvent& e) {
        if (e.kind != PlayerEvent::Kind::PhraseCaptured || e.gem < 0 || size_t(e.gem) >= p.chart().gems.size()) return;
        const int ph = p.chart().gems[size_t(e.gem)].phrase;
        if (ph < 0 || size_t(ph) >= p.chart().phrases.size()) return;
        auto it = unison_.find(p.chart().phrases[size_t(ph)].startTick);
        if (it == unison_.end() || it->second.second < 2) return;
        // Members out of play neither block nor get it (RB 0x82465950, 0x82465C00) [C].
        int outNow = (!vocal_ && player0Out_) ? 1 : 0;
        for (const RbSeat& q : seats_) outNow += !q.vocal && q.out;
        if (++it->second.first + outNow == it->second.second && it->second.first >= 2) {
            // Every instrument captured it: the Unison bonus, a second
            // phrase's worth of Overdrive each (unison_phrase reward 2.0) [I].
            ++unisonBonuses_;
            bandNotices_.push_back({"UNISON BONUS!", t});
            auto boost = [&](Player& q) { q.setStarMeter(q.starMeter() + rules_.solo.starPower.phrase); };
            if (!vocal_) boost(*player_);
            for (RbSeat& st : seats_)
                if (!st.vocal) boost(*st.player);
        }
    };
    bool deployed = false;
    int deployer = -1;  // the first member who deployed this update (the saviour)
    for (const PlayerEvent& e : events0) {
        phraseCaptured(*player_, e);
        deployed |= e.kind == PlayerEvent::Kind::StarPowerStart;
        if (deployed && deployer < 0) deployer = 0;
    }
    for (RbSeat& st : seats_) {
        if (over) break;
        Player& p = *st.player;
        if (st.vocal) {
            float loud = 0, pitch = -1;
            if (st.mic) pitch = st.mic->poll(t, loud);
            else if (st.loud == -2 || st.loud >= 0) {
                pitch = st.vocal->targetPitch(t);
                loud = st.vocal->noteAt(t) ? 0.3f : 0.0f;
            }
            st.pitch = pitch;
            if (!st.mic) st.loud = loud > 0 ? loud : -2;
            else st.loud = loud;
            if (!st.out) st.vocal->sing(t, pitch, loud);
            const bool wasOd = st.vocal->overdriveActive();
            st.vocal->update(t);
            deployed |= !wasOd && st.vocal->overdriveActive();
            if (deployed && deployer < 0) deployer = int(&st - seats_.data()) + 1;
            for (const VocalPlayer::Event& e : st.vocal->takeEvents()) {
                if (e.kind != VocalPlayer::Event::Kind::PhraseRated) continue;
                st.lastRating = VocalPlayer::ratingName(e.rating), st.lastRatingMs = t;
                st.rating = std::clamp(st.rating + 0.1f * (float(int(e.rating)) / 4.0f - st.rating), 0.0f, 1.0f);  // RB 0x824673D0 [C]
                if (e.rating >= VocalPlayer::Rating::Okay) ++st.phrasesHit;
            }
            int mult = 1;
            if (auto it = rules_.rb.streakMultipliers.find("vocals"); it != rules_.rb.streakMultipliers.end())
                for (const auto& [count, m] : it->second)
                    if (st.vocal->streak() >= count) mult = m;
            p.setExternal(st.vocal->score(), st.vocal->streak(), mult, st.vocal->overdriveActive(), st.vocal->overdrive(), st.rating, st.phrasesHit);
        } else {
            if (st.bot && !st.out) st.bot->feed(p, t);
            if (st.bot && !st.out && st.bonus && !RbBonus::breLegacy()) st.bonus->autoplayCoda(t);  // audit 3 A6
            // Test aid (GD09_AUTODEPLOY=1): the band's autoplaying members deploy as soon as ready.
            if (static const bool autoDeploy = SDL_getenv("GD09_AUTODEPLOY") != nullptr; st.bot && !st.out && autoDeploy && p.starPowerReady()) p.starPowerButton(t);
            p.update(t);
            const std::vector<PlayerEvent> ev = p.takeEvents();
            if (st.bonus) st.bonus->update(p, ev, t);
            for (const PlayerEvent& e : ev) {
                phraseCaptured(p, e);
                deployed |= e.kind == PlayerEvent::Kind::StarPowerStart;
                if (deployed && deployer < 0) deployer = int(&st - seats_.data()) + 1;
                if (e.kind == PlayerEvent::Kind::Hit && ui_) ui_->gameEvent("hit", {Value::integer(int(&st - seats_.data()) + 1)});
            }
            st.rating = p.rockMeter();
        }
    }
    if (over) return;
    // The band's multiplier: bonuses multiplier[members deploying] for every
    // member (RB 0x8243F810, 0x824415A8) [C].
    {
        int deploying = (vocal_ ? vocal_->overdriveActive() : player_->starPowerActive()) ? 1 : 0;
        for (const RbSeat& st : seats_) deploying += st.vocal ? st.vocal->overdriveActive() : st.player->starPowerActive();
        const auto& bm = rules_.rb.bandMultiplier;
        const int bonus = bm.empty() ? 1 << std::min(deploying, 3) : bm[std::min<size_t>(size_t(deploying), bm.size() - 1)];
        player_->setBandBonus(bonus);
        if (vocal_) vocal_->setBandBonus(bonus);
        for (RbSeat& st : seats_) {
            st.player->setBandBonus(bonus);
            if (st.vocal) st.vocal->setBandBonus(bonus);
        }
    }
    // Failing out and saving (RB's Player states, 0x82444BB8; fail check
    // 0x824418C8, save loop 0x8243F548, deploy 0x82442B20) [C]: a member
    // whose meter falls to the lose level fails out (energy 0, every
    // member's deploy stopped); while out their meter drains below it by
    // crowd_loss_per_sec x (players - 1); another member's deploy saves
    // every member out who has failed at most twice (back at save_level,
    // judged again after time_to_return_from_brink) and costs the deployer
    // save_energy instead of Overdrive; the band fails when the members'
    // weighted meter (equal weights, scoring.dtb (weights)) is under
    // multiplayer_lose_level. [I: the lose level as the meter's 0, the
    // brink kept as muted judging-on.]
    const float t0 = t;
    auto isOut = [&](int idx) { return idx == 0 ? player0Out_ : seats_[size_t(idx - 1)].out; };
    // A member's track letter for worldbase.dta's BFTB_<B|D|G|V>_FAIL / _REVIVE.
    auto bftbLetter = [&](int idx) -> std::string {
        const std::string part = idx == 0 ? (vocal_ ? std::string("vocals") : parts_[0]) : seats_[size_t(idx - 1)].part;
        return part == "bass" ? "B" : part == "drum" || part == "drums" ? "D" : part == "vocals" ? "V" : "G";
    };
    auto setOut = [&](int idx, bool v) { (idx == 0 ? player0Out_ : seats_[size_t(idx - 1)].out) = v; };
    auto rating = [&](int idx) {
        if (idx == 0) return vocal_ ? vocalRating_ : player_->rockMeter();
        return seats_[size_t(idx - 1)].rating;
    };
    auto setRating = [&](int idx, float v) {
        if (idx == 0) { if (vocal_) vocalRating_ = v; else player_->setCrowdRating(v); return; }
        RbSeat& st = seats_[size_t(idx - 1)];
        st.rating = v;
        if (!st.vocal) st.player->setCrowdRating(v);
    };
    auto spend = [&](int idx, float cost) {
        if (idx == 0) { if (vocal_) vocal_->spendSave(cost); else player_->spendSave(cost); return; }
        RbSeat& st = seats_[size_t(idx - 1)];
        if (st.vocal) st.vocal->spendSave(cost); else st.player->spendSave(cost);
    };
    for (int k = 0; k < players; ++k)
        if (!isOut(k) && rating(k) <= 0.0f) {
            setOut(k, true);
            ++fails_[size_t(k)], outMs_[size_t(k)] = t0;
            for (int q = 0; q < players; ++q) spend(q, q == k ? 1.0f : 0.0f);  // its energy gone, every deploy stopped
            bandNotices_.push_back({"PLAYER " + std::to_string(k + 1) + " FAILED!", t0});
            if (!envOn("GD09_FAILSHOTS_LEGACY")) rbCamCues_.push_back({t0, "BFTB_" + bftbLetter(k) + "_FAIL", false});
        }
    if (deployed) {
        bool saved = false;
        for (int k = 0; k < players; ++k)
            if (isOut(k) && fails_[size_t(k)] <= 2) {
                setOut(k, false), ++saves_, saved = true;
                setRating(k, rules_.rb.saveLevel);
                // Back from the brink after time_to_return_from_brink, at the first
                // gem from then (RB 0x82442060, 0x82452E68) [C].
                Player* who = k == 0 ? player_.get() : seats_[size_t(k - 1)].player.get();
                const auto& gems = who->chart().gems;
                const float back = t0 + rules_.rb.timeToReturnFromBrink * 1000.0f;
                int g = 0;
                while (g < int(gems.size()) && gems[size_t(g)].ms < back) ++g;
                who->skipUntil(g);
                bandNotices_.push_back({"PLAYER " + std::to_string(k + 1) + " SAVED!", t0});
                // player.dta save_player: the world's player_saved with the
                // causer's track; player_saved_activate 0.35 s later [C data].
                if (!envOn("GD09_FAILSHOTS_LEGACY")) rbCamCues_.push_back({t0 + 350.0f, "BFTB_" + bftbLetter(deployer < 0 ? 0 : deployer) + "_REVIVE", true});
            }
        if (saved)
            for (int q = 0; q < players; ++q) {
                const bool active = q == 0 ? (vocal_ ? vocal_->overdriveActive() : player_->starPowerActive())
                                           : (seats_[size_t(q - 1)].vocal ? seats_[size_t(q - 1)].vocal->overdriveActive() : seats_[size_t(q - 1)].player->starPowerActive());
                if (active) spend(q, rules_.rb.saveEnergy);
            }
    }
    // The band's Big Rock Ending: all bank or all lose once every
    // instrument member resolved it (RB 0x82440838) [C].
    {
        std::vector<std::pair<RbBonus*, Player*>> cod;
        if (rbBonus_ && rbBonus_->hasCoda()) cod.push_back({rbBonus_.get(), player_.get()});
        for (RbSeat& st : seats_)
            if (st.bonus && st.bonus->hasCoda()) cod.push_back({st.bonus.get(), st.player.get()});
        bool all = !cod.empty(), anyBlown = false;
        for (auto& [b, p] : cod) {
            b->setDeferCoda(true);
            all = all && b->codaResolved();
            anyBlown = anyBlown || (b->codaResolved() && !b->codaHit());
        }
        if (all)
            for (auto& [b, p] : cod) anyBlown ? b->loseCoda(t0) : b->bankCoda(*p, t0);
    }
    float sum = 0;
    for (int k = 0; k < players; ++k)
        sum += isOut(k) ? -(t0 - outMs_[size_t(k)]) * rules_.rb.crowdLossPerSec * 0.001f * float(players - 1) : rating(k);
    const bool noFail = options_.noFail || enhancedValue("no_fail") == "on" || bot_ != nullptr;
    if (!noFail && !songLost() && sum / float(players) < rules_.rb.multiplayerLoseLevel) player_->forceFail();
}

void App::drawSeats(float t, float speed) {
    for (size_t seatIx = 0; seatIx < seats_.size(); ++seatIx) {
        RbSeat& st = seats_[seatIx];
        if (st.vocal) {
            VocalTrackView::State vs;
            vs.t = t + float(videoOffsetMs_);
            vs.voicePitch = st.pitch, vs.loudness = std::max(0.0f, st.loud);
            vs.lastRating = st.lastRating, vs.lastRatingMs = st.lastRatingMs;
            vs.milos = milos_.get(), vs.cache = sceneCache_.get();  // RB2's vocal track scene (C10)
            vs.overdriveActive = st.vocal->overdriveActive(), vs.overdrive = st.vocal->overdrive();
            vs.gemTracks = (rbTrack_ && !vocal_ ? 1 : 0) + int(std::count_if(seats_.begin(), seats_.end(), [](const RbSeat& q) { return !q.vocal; }));
            // C42: the vocal track's play_intro with the panel's (on_extend),
            // and its warning under the crowd's bad level (0.33, as the gem tracks').
            vs.introAtMs = rbExtendMs_, vs.danger = !st.out && st.rating < 0.33f;
            // C48: the labels through the HUD's styles, the beat rates, the name.
            vs.hud = rbHud_ && rbHud_->loaded() ? rbHud_.get() : nullptr, vs.tempo = &song_->tempo;
            vs.labelAtMs = rbExtendMs_, vs.playerName = "Player " + std::to_string(seatIx + 2);
            harmonyParts(vs, st.harmony);
            vocalView_.draw(canvas_, song_->vocals, *st.vocal, vs);
            continue;
        }
        if (!st.track) continue;
        RbTrackView::PlayerView pv;
        const Player* p = st.player.get();
        pv.chart = &p->chart();
        pv.labelHud = rbHud_ && rbHud_->loaded() ? rbHud_.get() : nullptr;  // card C6
        pv.hit = [p](int i) { return p->gemHit(i) || !p->owned(i); };
        pv.missed = [p, t](int i) { return !p->gemHit(i) && p->chart().gems[size_t(i)].ms < t - 150.0f; };
        pv.phraseIntact = [p](int ph) { return p->phraseIntact(ph); };
        pv.overdriveActive = p->starPowerActive();
        pv.heldGem = p->sustainGem();
        pv.whammy = p->whammyBar();
        pv.heldFrets = p->heldFrets();
        pv.baseMultiplier = p->baseMultiplier();
        pv.struck = [p](int i) { return p->gemHit(i); };
        pv.soloActive = st.bonus && st.bonus->soloShare(t) >= 0;
        if (st.bonus) pv.fills = &st.bonus->shownFills();
        if (st.bonus && st.bonus->hasCoda() && !RbBonus::breLegacy()) {
            pv.codaStartMs = st.bonus->codaStartMs(), pv.codaEndMs = st.bonus->codaLanesEndMs();
            for (int l = 0; l < 5; ++l) pv.codaStruck[size_t(l)] = st.bonus->codaLaneStruck(l);
        }
        pv.failed = songLost() || p->failed();  // the track retracts (GAP-035)
        pv.won = wonSent_ || exploded_;
        // Drums now keep native lanes (0 kick .. 4 green), so the gem bit is
        // the track lane directly (laneOfBit's default identity).
        st.track->setIntroAt(rbIntroAt(rbTrackSpot(int(seatIx))));  // gem_track_index: its place (C42)
        st.track->draw(canvas_.renderer(), *sceneCache_, *song_, pv, t + float(videoOffsetMs_), speed);
    }
}

// The band's numbers under each track: score, multiplier, the Overdrive and
// crowd meters, FAILED; the band's score at the top [I: a stand-in for RB's
// own HUD (track/gen/scoreboard.milo, band_power_meter.milo, crowd_meter.milo)].
void App::drawBandHud(float t) {
    canvas_.flush();
    struct Row {
        std::string part;
        const Player* p;
        float rating;
        bool out;
    };
    std::vector<Row> rows;
    if (!vocal_) rows.push_back({parts_[0], player_.get(), player_->rockMeter(), player0Out_});
    for (const RbSeat& st : seats_)
        if (!st.vocal) rows.push_back({st.part, st.player.get(), st.rating, st.out});
    const float w = kScreenW / float(std::max<size_t>(1, rows.size()));
    for (size_t i = 0; i < rows.size(); ++i) {
        const Row& r = rows[i];
        const float x = w * float(i) + 12, y = kScreenH - 46;
        char b[64];
        std::snprintf(b, sizeof b, "%s %d x%d", r.part.c_str(), r.p->score(), r.p->multiplier());
        canvas_.text(x, y, 1.5f, r.out ? SDL_Color{240, 80, 70, 255} : SDL_Color{235, 235, 240, 255}, r.out ? r.part + " FAILED" : std::string(b));
        canvas_.fillRect(x, y + 16, w - 40, 6, {30, 30, 40, 220});
        canvas_.fillRect(x, y + 16, (w - 40) * r.p->starMeter(), 6, r.p->starPowerActive() ? SDL_Color{120, 220, 255, 255} : SDL_Color{240, 200, 70, 255});
        canvas_.fillRect(x, y + 24, w - 40, 4, {30, 30, 40, 220});
        canvas_.fillRect(x, y + 24, (w - 40) * r.rating, 4, r.rating < 0.25f ? SDL_Color{230, 60, 50, 255} : SDL_Color{110, 210, 90, 255});
    }
    char b[48];
    std::snprintf(b, sizeof b, "BAND %d", gameCounter(0, "band_score"));
    canvas_.text(kScreenW - 260, kScreenH - 70, 2, {255, 230, 120, 255}, b);
    for (const auto& [text, ms] : bandNotices_)
        if (t - ms >= 0 && t - ms < 2500) canvas_.textCentered(kScreenW * 0.5f, 290, 3, {255, 235, 120, 255}, text);
}

// RB's stars for a player (RbBonus::stars with the band's instrument set,
// the solo bonus base, the player's difficulty) [C: the rule; I: the base].
float App::rbStarsOrProgress(const Player* p, bool progress) const {
    std::vector<std::string> set{vocal_ ? "vocals" : parts_[0]};
    for (const RbSeat& st : seats_) set.push_back(st.part);
    for (std::string& x : set)
        if (x == "drum") x = "drum";
    int base = p->baseScore(), bonus = rbBonus_ && p == player_.get() ? rbBonus_->soloBonusMax() : 0;
    if (vocal_ && p == player_.get()) base = int(vocal_->phrases()) * int(rules_.rb.vocals.count("phrase_value") ? rules_.rb.vocals.at("phrase_value")[size_t(std::clamp(difficulties_[0], 0, 3))] : 400);
    for (const RbSeat& st : seats_)
        if (st.player.get() == p && st.bonus) bonus = st.bonus->soloBonusMax();
    const int diff = p == player_.get() ? difficulties_[0] : 3;
    // Audit 3 D3: one player (no band) goes by star_thresholds' own
    // (thresholds ...) (0.3 .. 3.0, gold at 4.0 x base; measured: gold at
    // 98,147 on Today Expert guitar, base ~24,500), the band's by
    // band_thresholds; difficulty_thresholds still needs Expert for gold.
    // GD09_SOLOSTARS_LEGACY=1: the band's table for one player too.
    static const bool soloLegacy = SDL_getenv("GD09_SOLOSTARS_LEGACY") != nullptr;
    // C15 (docs/spec/gd09_r9_scenes_shots_post.md 6.1): The Beatles never
    // reads the plain (thresholds) list: one player takes the band_thresholds
    // row of its instrument (guitar: gold at 4.52 x base) with the difficulty
    // gate. The original stays cream at the end of I Feel Fine (69,191, base
    // 16,633: gold at 75,181) and Come Together (92,450, base 21,272: gold at
    // 96,149), where ours went gold at 4.0 x (audit a2 D12).
    // GD09_SOLOTHRESH_LEGACY=1: the (thresholds) list as before.
    static const bool soloThreshLegacy = SDL_getenv("GD09_SOLOTHRESH_LEGACY") != nullptr;
    if (!soloLegacy && soloThreshLegacy && seats_.empty() && !player2_) {
        float v = progress ? RbBonus::starProgress(rules_, p->score(), base, bonus, {"(solo)"}, diff)
                           : float(RbBonus::stars(rules_, p->score(), base, bonus, {"(solo)"}, diff));
        if (v >= 6.0f && size_t(5) < rules_.rb.difficultyStarThresholds.size() && diff < rules_.rb.difficultyStarThresholds[5]) v = 5.0f;
        return v;
    }
    return progress ? RbBonus::starProgress(rules_, p->score(), base, bonus, set, diff)
                    : float(RbBonus::stars(rules_, p->score(), base, bonus, set, diff));
}
int App::rbStars(const Player* p) const { return int(rbStarsOrProgress(p, false)); }
float App::rbStarProgress(const Player* p) const { return rbStarsOrProgress(p, true); }

// Overdrive's length on the vocals: band_energy's deploy beats (32,
// scoring.dtb) at the song's mean beat [I: RB drains by the tempo map].
float App::overdriveDrainMs() const {
    if (!song_ || song_->beats.size() < 2) return 16000.0f;
    const float beatMs = (song_->beats.back().ms - song_->beats.front().ms) / float(song_->beats.size() - 1);
    return 32.0f * beatMs;
}

// One frame of the singer: the voice (the microphone, the file, or the
// autoplay singing the target), the judge, its ratings into the crowd
// meter and the HUD's numbers [I: the crowd steps per rating].
void App::updateVocals(float t) {
    float loud = 0, pitch = -1;
    if (mic_) pitch = mic_->poll(t, loud), micLoud_ = pitch > 0;  // talking: a pitch heard [I]
    if (bot_ && !mic_) {
        pitch = vocal_->targetPitch(t);
        loud = vocal_->percussionDue(t) ? 0.6f : vocal_->noteAt(t) ? 0.3f : 0.0f;  // taps the tambourine's gems
    }
    if (t < voiceShoutUntilMs_) loud = 1.0f, pitch = -1;
    voicePitch_ = pitch, voiceLoud_ = loud;
    if (SDL_getenv("GD09_VOCALLOG")) {
        static float next = 0;
        if (t >= next) next = t + 2000, SDL_Log("vocals %.0f: pitch %.1f loud %.2f target %.1f phrase %d score %d drawn %d", double(t), double(pitch), double(loud), double(vocal_->targetPitch(t)), vocal_->phraseAt(t), vocal_->score(), vocalView_.notesDrawn());
    }
    vocal_->sing(t, pitch, loud);
    vocal_->update(t);
    for (const VocalPlayer::Event& e : vocal_->takeEvents()) {
        if (e.kind != VocalPlayer::Event::Kind::PhraseRated) continue;
        vocalRatingName_ = VocalPlayer::ratingName(e.rating);
        vocalRatingMs_ = t;
        // RB 0x824537E8 -> 0x824673D0 [C]: the meter moves toward rating / 4 by
        // the vocals' crowd phrase_weight (0.1, scoring.dtb) each phrase.
        vocalRating_ = std::clamp(vocalRating_ + 0.1f * (float(int(e.rating)) / 4.0f - vocalRating_), 0.0f, 1.0f);
        if (e.rating >= VocalPlayer::Rating::Okay) ++vocalPhrasesHit_;
    }
    int mult = 1;
    if (auto it = rules_.rb.streakMultipliers.find("vocals"); it != rules_.rb.streakMultipliers.end())
        for (const auto& [count, m] : it->second)
            if (vocal_->streak() >= count) mult = m;
    player_->setExternal(vocal_->score(), vocal_->streak(), mult, vocal_->overdriveActive(), vocal_->overdrive(), vocalRating_, vocalPhrasesHit_);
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
        // A3-052: Rock Band's track intro is track_panel.dta on_extend at
        // song time 0 (game.dta intro_start): track_beg.cue when the mode's
        // (play_track_intro_sfx) is TRUE (the default, config/modes.dta)
        // [C data]; GH2's sequence at -2 s played while the intro shot was
        // still up. GD09_INTROSFX_LEGACY=1: GH2's sequence.
        static const bool introSfxLegacy = SDL_getenv("GD09_INTROSFX_LEGACY") != nullptr;
        if (!introSfxLegacy && rules_.rb.spotlightPhrase > 0) {
            if (introSfx_ == 0 && t >= rbExtendMs_) introSfx_ = 1, playSfxArgs("track_beg.cue", fxMuted_ ? -96.0f : fxVolumeDb_, 0, 0);
        } else
            while (introSfx_ < int(std::size(kIntro)) && t >= extendAtMs_ + kIntro[introSfx_].atMs)
                playSfxArgs(kIntro[introSfx_++].sfx, fxMuted_ ? -96.0f : fxVolumeDb_, 0, 0);
    }
    if (!controllersLive_ && t > kControllersLiveMs) {
        controllersLive_ = true;
        for (int p = 0; p < 2; ++p) {
            Player* pl = p == 0 ? player_.get() : player2_.get();
            if (!pl || botFor(pl)) continue;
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
        else if (e.kind == PlayerEvent::Kind::PhraseCaptured) {
            // A3-051: Rock Band's award sounds with the award (the phrase's
            // last gem hit, the track's flash), not GH2's 0.2 s later [M: the
            // original's flash one frame after the last gem; I: the sound with
            // it]. GD09_ODSOUND_LEGACY=1: 0.2 s later.
            static const bool odLegacy = SDL_getenv("GD09_ODSOUND_LEGACY") != nullptr;
            pendingAwardMs_ = lastT_ + (odLegacy || !(rules_.rb.spotlightPhrase > 0) ? 200.0f : 0.0f);
        }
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
        // RB has no matcher handlers: config/player.dta's player handlers
        // take (miss $player_num $slot) and play miss_gtr.cue / miss_bass /
        // miss_kick.cue / miss_drum by the track type [C data]; the port
        // sent GH2's matcher only, so a miss was silent (GD09-057).
        if (matcher && matcher->handler("miss")) ui_->callScript(matcher, "miss", {num});
        else ui_->callScript(perf, "miss", {num, Value::integer(e.slot >= 0 ? e.slot : std::max(0, slot(e.gem)))});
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
    // Rock Band's player.dta: deploy / stop_deploy (rp_deployed_<track>.cue,
    // rp_depleted_<track>.cue, the track's deploy) [C data]; GH2's start_using / stop_using.
    case K::StarPowerStart: ui_->callScript(perf, perf && perf->handler("deploy") ? "deploy" : "start_using", {num}); break;
    case K::StarPowerEnd: ui_->callScript(perf, perf && perf->handler("stop_deploy") ? "stop_deploy" : "stop_using", {num}); break;
    case K::WhammyStart: ui_->callScript(perf, "whammy_start", {}); break;
    case K::WhammyEnd: ui_->callScript(perf, "whammy_end", {}); break;
    case K::StarGemHit: ui_->callScript(perf, "star_gem_hit", {}); break;
    default: break;
    }
}

void App::updateSong(float t) {
    updateIntro(t);
    // A3-012: a tutorial song's EVENTS track carries the lesson's sync texts
    // ([sync_with_tutorial], [sync_with_tutorial_nopause],
    // [enable_sync_with_tutorial], tutorial/tutorial_events.dta): RB's game
    // sends each to its sinks as a message when its time passes (the
    // tutorial state panel adds tutorials_event_handlers as a sink; the
    // sync pauses the song for the lesson) [C data; I: the native's send
    // read from the scripts]. Only on a tutorials_ screen; one-word texts.
    // GD09_TUTEVENTS_LEGACY=1: not sent.
    static const bool tutEventsLegacy = SDL_getenv("GD09_TUTEVENTS_LEGACY") != nullptr;
    if (!tutEventsLegacy && ui_ && song_ && ui_->currentScreen().rfind("tutorials_", 0) == 0) {
        if (t < tutEventMs_ - 500.0f) tutEvent_ = 0;
        while (tutEvent_ < song_->events.size() && song_->events[tutEvent_].ms <= t) {
            const std::string txt = song_->events[tutEvent_++].text;
            if (txt.empty() || txt.find_first_not_of("abcdefghijklmnopqrstuvwxyz_0123456789") != std::string::npos) continue;
            static const bool log = SDL_getenv("GD09_HUDLOG") != nullptr;
            if (log) SDL_Log("tutorial event: %s at %.0f ms", txt.c_str(), double(t));
            ui_->gameEvent(txt);
        }
        tutEventMs_ = t;
    }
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
        if (bot_ && rbBonus_ && !RbBonus::breLegacy()) rbBonus_->autoplayCoda(t);  // audit 3 A6
        // The autoplay drummer plays a shown fill as a player does (a pad
        // every 150 ms, the lanes in turn): RB's crash deploys only after
        // crash_fill_ready_hits strikes in the fill (RbBonus::codaStrike)
        // [test aid, GD09-073: the autoplay hit the crash alone, never deployed].
        // Only for the walks (od_auto): the original's autoplay strikes no
        // pad in a fill and so never deploys by one (card C20, its drums run).
        if (bot_ && walk_ && walk_->fillStrikes() && rbBonus_ && rbBonus_->fillActive(t) && t - botFillStrikeMs_ >= 150.0f)
            rbBonus_->codaStrike(botFillLane_++ % 4, t), botFillStrikeMs_ = t;
        // A test aid: GD09_AUTODEPLOY=1 deploys Overdrive as soon as it is ready.
        static const bool autoDeploy = SDL_getenv("GD09_AUTODEPLOY") != nullptr;
        if (bot_ && autoDeploy && player_->starPowerReady()) player_->starPowerButton(t);
        // GD09_AUTODEPLOY_AT=<song ms>[,...]: the autoplay presses Select at those
        // song times (card C20: the reference guitar run deployed at 40.23 s).
        if (static const std::vector<float> deployAt = [] {
                std::vector<float> v;
                for (const char* p = SDL_getenv("GD09_AUTODEPLOY_AT"); p && *p;) {
                    char* end = nullptr;
                    const float x = std::strtof(p, &end);
                    if (end == p) break;
                    v.push_back(x), p = *end == ',' ? end + 1 : end;
                }
                return v;
            }();
            bot_ && !deployAt.empty()) {
            static size_t nextDeploy = 0;
            while (nextDeploy < deployAt.size() && t >= deployAt[nextDeploy]) {
                if (player_->starPowerReady()) player_->starPowerButton(t);
                ++nextDeploy;
            }
        }
        if (t >= failAtMs_ && !songLost()) {
            if (coopBand_) coopBand_->forceFail();
            else player_->forceFail();
        }
        player_->update(t);
        // Development aid (card C20): GD09_SCORELOG=1 logs the score curve every 250 ms of song time.
        if (static const bool scoreLog = SDL_getenv("GD09_SCORELOG") != nullptr; scoreLog) {
            static float nextLog = -1e9f;
            static int lastScore = -1;
            // GD09_SCORELOG=2: also every change (the note-by-note score curve, C40).
            static const bool everyChange = std::string(SDL_getenv("GD09_SCORELOG")) == "2";
            if (t >= nextLog || (everyChange && player_->score() != lastScore))
                lastScore = player_->score(),
                nextLog = std::floor(t / 250.0f) * 250.0f + 250.0f,
                SDL_Log("scorelog %.0f %d %d %d %.3f %d fills %d/%d", double(t), player_->score(), player_->notesHit(), player_->multiplier(), double(player_->starMeter()),
                        int(player_->starPowerActive()), rbBonus_ ? rbBonus_->fillsDeployed() : -1, rbBonus_ ? rbBonus_->fillsShown() : -1);
        }
        if (vocal_) updateVocals(t);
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
    if (rbBonus_ && !over) rbBonus_->update(*player_, events, t);
    if (!seats_.empty()) updateSeats(t, over || paused_, events);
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
    if (const char* w = SDL_getenv("GD09_WHAMMYLOG")) {  // development aid: a moving bar, logs the deepest lag so far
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
        if (band_ && (songLost() || t >= song_->endMs)) band_->expectEndShots(rbShots_.count(songLost() ? "LOSE" : "WIN") != 0);
        if (songLost()) worldDriver_.gameLost(*world_);
        else if (t >= song_->endMs) worldDriver_.gameWon(*world_);
        world_->update();
        if (lighting_) lighting_->update();
        if (band_) {
            const gfx::Vec3 c = venueView_->camera().position();
            const std::array<float, 3> cam{c.x, c.y, c.z};
            // r68 H5-H6: the hair polls once per world frame: the paced
            // rate (emulate_fps) and whether this frame draws a new world
            // picture (GD09_WORLD_CLOCK_LEGACY=1: unpaced, 60 Hz).
            bool due = true;
            static const bool legacyClock0 = SDL_getenv("GD09_WORLD_CLOCK_LEGACY") != nullptr;
            const int pf = legacyClock0 ? 0 : canvas_.renderer().post().peekWorldFrame(due);
            // gd09 C7 (r5 spec 5.1): the Beatles' hair steps at a fixed 60,
            // one step per 60 Hz tick (no paced gate). GD09_P9HAIR_LEGACY=1: the gate.
            static const bool p9HairLegacy = SDL_getenv("GD09_P9HAIR_LEGACY") != nullptr;
            if (!chr::hairClockLegacy() && (!p9_ || p9HairLegacy)) chr::setHairWorldFrame(pf, due);
            band_->update(world_->seconds(), world_->beats(), &cam);
            chr::clearHairWorldFrame();
        }
        {
            // The world clock (GD09-102): the shake and the hair step at the
            // world's paced rate (24 under ProFilm); GD09_WORLD_CLOCK_LEGACY=1: 60.
            static const bool legacyClock = SDL_getenv("GD09_WORLD_CLOCK_LEGACY") != nullptr;
            const int wf = legacyClock ? 0 : canvas_.renderer().post().worldFps();
            // r67 B2 (GD09_HAIR60_B9=1): the hair at a fixed 60 Hz,
            // substepped; GD09_HAIRRATE_LEGACY=1: the paced rate, accumulated.
            chr::setHairStepHz(chr::hairFixedRate() ? 60 : (wf > 0 ? wf : 60));
            chr::setHairLogClock(t / 1000.0);
            if (director_) director_->setShakeStepHz(float(wf > 0 ? wf : 60));
        }
        if (director_) {
            director_->setStarPower(player_->starPowerActive() || (player2_ && player2_->starPowerActive()));
            rbShots(t);
            // The Beatles' director on the song clock (gd09 spec 3.3 / 3.4).
            if (p9_) {
                p9_->setCurrentShot(director_->shot());
                p9_->update(double(t) / 1000.0);
                // gd09 C16 (r9 3.1): the dir change's placement (and envs,
                // outfits, start trigger) comes before the cut, so the new
                // shot's teleports are not undone. GD09_P9PLACEORDER_LEGACY=1: cut first.
                static const bool placeOrderLegacy = SDL_getenv("GD09_P9PLACEORDER_LEGACY") != nullptr;
                const scene::CamShot* p9Cut = p9_->takeShot();
                if (p9Cut && placeOrderLegacy) director_->forceShot(p9Cut), p9Cut = nullptr;
                // gd09 C16 (r9 0): the new current dir's start trigger; the previous one reset.
                auto p9Reset = [this](const scene::EventTrigger* r) {
                    if (!r || !world_) return;
                    for (const auto& a : r->anims) {
                        const scene::Object* o = r->dir ? r->dir->resolve(a.anim) : nullptr;
                        if (!o) o = venue_->find(a.anim);
                        if (o) world_->stopAnimation(o);
                    }
                };
                if (const scene::EventTrigger *fire = nullptr, *reset = nullptr; world_ && p9_->takeStartTrigger(fire, reset)) {
                    p9Reset(reset);
                    if (fire) world_->trigger(fire);
                    if (SDL_getenv("GD09_SHOTLOG")) SDL_Log("p9: start trigger %s (reset %s) at %.2f s", fire ? fire->name.c_str() : "-", reset ? reset->name.c_str() : "-", double(t) / 1000.0);
                }
                // r5 spec 8: game_won_finale: film_rooftop; +1 s transition_white
                // forced at 0.5; +3 s transition_white interp + transition_black at 1.
                if (p9FinaleAt_ >= 0) {
                    const double dt = double(t) / 1000.0 - p9FinaleAt_;
                    auto pp = [this](const char* n) { return venue_->find<scene::PostProc>(n); };
                    if (p9FinaleStep_ == 0) p9_->setPostProcInterp(pp("film_rooftop.pp"), pp("film_rooftop.pp"), 0), p9FinaleStep_ = 1;
                    if (p9FinaleStep_ == 1 && dt >= 1) p9_->setForcePostProc(pp("transition_white.pp"), 0.5f), p9FinaleStep_ = 2;
                    if (p9FinaleStep_ == 2 && dt >= 3) {
                        p9_->setPostProcInterp(pp("transition_white.pp"), pp("transition_white.pp"), 0);
                        p9_->setForcePostProc(pp("transition_black.pp"), 1);
                        p9FinaleStep_ = 3;
                    }
                }
                // r5 spec 5.2: dream_outfit pending -> the outfits, amps and mixer.
                // gd09 C9 (r6 6.2 item 1): the pending flag waits for the band
                // (C8 took it while band_ was still null and lost the first
                // switch). GD09_P9OUTFITWAIT_LEGACY=1: taken either way.
                static const bool waitLegacy = SDL_getenv("GD09_P9OUTFITWAIT_LEGACY") != nullptr;
                if (std::string sym; (band_ || waitLegacy) && p9_->takeDreamOutfit(sym) && band_) {
                    const bool abbey = p9_->abbey();
                    const bool useDream = p9_->dream() && (sym.empty() ? !abbey : sym == "dream");
                    band_->p9DreamOutfit(useDream, abbey);
                }
                // gd09 C9 (r6 1.2 step 1): each member's `<m>.env` of the current dir, on every dir change.
                if (band_ && p9_->envGen() != p9_->envApplied) {
                    p9_->envApplied = p9_->envGen();
                    for (const char* m : {"george", "john", "paul", "ringo"}) band_->p9SetEnv(m, p9_->memberEnv(m));
                }
                // The waypoint configuration places the band (spec 4.10). GD09_P9WAYPOINT_LEGACY=1: chars.milo's spots.
                static const bool wpLegacy = SDL_getenv("GD09_P9WAYPOINT_LEGACY") != nullptr;
                if (band_ && p9_->waypoints() && p9_->placement() != p9_->placedApplied && !wpLegacy) {
                    p9_->placedApplied = p9_->placement();
                    const int slot = p9_->slot();
                    // gd09 C9 (r6 2.1): the entries after the members (the
                    // members' lights, the mics) take the slot's transform
                    // as their local one; the byte is unused for them.
                    // GD09_P9WPLIGHTS_LEGACY=1: left where the venue put them.
                    static const bool wpLightsLegacy = SDL_getenv("GD09_P9WPLIGHTS_LEGACY") != nullptr;
                    for (const auto& e : p9_->waypoints()->entries)
                        if (slot >= 0 && size_t(slot) < e.slots.size()) {
                            if (!band_->member(e.object) && !wpLightsLegacy && world_) {
                                if (scene::Object* o = p9_->findInCurrent(e.object); o && gfx::transOf(o)) world_->pose().setLocal(o, e.slots[size_t(slot)].first);
                                continue;
                            }
                            band_->p9Place(e.object, e.slots[size_t(slot)].first, e.slots[size_t(slot)].second);
                            if (SDL_getenv("GD09_SHOTLOG")) {
                                const scene::Xfm& x = e.slots[size_t(slot)].first;
                                SDL_Log("p9: place %s slot %d at %.1f %.1f %.1f shown %d", e.object.c_str(), slot, double(x.pos[0]), double(x.pos[1]), double(x.pos[2]), int(e.slots[size_t(slot)].second));
                            }
                        }
                    // gd09 C16 (r9 0): the slot's trigger, when it differs from
                    // the one fired last: reset that one, fire this one
                    // (Abbey Road's ns_kP9*_lights.trig, Shea's ns_vox_hide).
                    // GD09_P9SLOTTRIG_LEGACY=1: none.
                    static const bool slotTrigLegacy = SDL_getenv("GD09_P9SLOTTRIG_LEGACY") != nullptr;
                    const auto& trs = p9_->waypoints()->triggers;
                    const scene::EventTrigger* st = nullptr;
                    if (slot >= 0 && size_t(slot) < trs.size() && !trs[size_t(slot)].empty()) st = p9_->findTrig(p9_->currentDir(), trs[size_t(slot)]);
                    if (!slotTrigLegacy && world_ && st != p9SlotTrig_) {
                        p9Reset(p9SlotTrig_);
                        if (st) world_->trigger(st);
                        if (SDL_getenv("GD09_SHOTLOG")) SDL_Log("p9: slot %d trigger %s", slot, st ? st->name.c_str() : "-");
                        p9SlotTrig_ = st;
                    }
                }
                if (p9Cut) director_->forceShot(p9Cut);
            }
            director_->update();
            // Development aid: GD09_FORCE_SHOT=<CamShot> plays that shot whenever another starts;
            // #N the venue's N-th BandCamShot by name (the rb_look walk's fixed shots).
            if (const char* fs = SDL_getenv("GD09_FORCE_SHOT"))
                if (const auto* shot = forcedShot(fs); shot && director_->shot() != shot) {
                    director_->forceShot(shot);
                    director_->update();
                }
            if (director_->hasCamera()) venueView_->setCamera(director_->camera());
            rbCutAimProbe();
        }
        if (begun_ && t <= float(kTrackExtendMs)) {
            const gfx::Vec3 c = venueView_->camera().position();
            if (!introCamSet_) introCamSet_ = true, introCam0_ = c;
            const double dx = c.x - introCam0_.x, dy = c.y - introCam0_.y, dz = c.z - introCam0_.z;
            introCamTravel_ = std::sqrt(dx * dx + dy * dy + dz * dz);
        }
        // Development aid: GD09_FACE_CAM=<member>[:<distance>[:<degrees>[:<bone>[:<height>]]]] (guitarist0,
        // singer, ...) frames that member's head (or bone) from the director camera's side, turned
        // <degrees> about it (180: from behind), <height> units above it, to check the faces.
        if (const char* fc = SDL_getenv("GD09_FACE_CAM"); fc && *fc && band_) {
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
                // <degrees> "f": in front of the face (level, square to the
                // line between the eyes, on the side the eyes look), whatever
                // way the member turns; <bone> then is only the target
                // (GD09-112 close shots).
                scene::Xfm el, er;
                if (f.size() > 2 && f[2] == "f" && band_->objectXfm(who, "bone_L-eye.mesh", el) && band_->objectXfm(who, "bone_R-eye.mesh", er)) {
                    const gfx::Vec3 across{er.pos[0] - el.pos[0], er.pos[1] - el.pos[1], 0};
                    gfx::Vec3 fwd = gfx::normalize(gfx::Vec3{-across.y, across.x, 0});
                    if (fwd.x * el.rot[3] + fwd.y * el.rot[4] < 0) fwd = fwd * -1.0f;
                    dir = fwd;
                }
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
        if (band_) band_->expectEndShots(rbShots_.count("WIN") != 0), band_->setResult(true);
        if (!p9OverSent_) p9OverSent_ = true, p9GameOver(true);
        // $encore: the crowd calls for an encore (0x822CA6E0), every player's crowd full.
        if (encoreCheck_)
            for (int p = 0; p < 2; ++p)
                if (Player* pl = p == 0 ? player_.get() : player2_.get()) pl->setCrowdRating(1.0f);
        ui_->gameEvent("game_won_msg", {Value::integer(encoreCheck_ ? 1 : 0)});
        ui_->gameEvent("game_won");  // RB's game panel (ui/game.dta game_won) [C data]
        ui_->gameEvent("game_over");
    }
    if (!wonSent_ && !lostSent_ && songLost()) {
        lostSent_ = true, overNs_ = now, overT_ = t, outroAtNs_ = now + uint64_t(kLoseOutroMs * 1e6);
        if (band_) band_->expectEndShots(rbShots_.count("LOSE") != 0), band_->setResult(false);
        if (!p9OverSent_) p9OverSent_ = true, p9GameOver(false);
        ui_->gameEvent("game_lost");
        if (encoreCheck_) ui_->gameEvent("encore_lost");
        ui_->gameEvent("game_over");
    }
    // Audit 3 B5 / C: with Rock Band's camera chain, game_outro comes when
    // the win / lose chain has run (none found: at once); GD09_WINCHAIN_LEGACY=1:
    // the fixed delays.
    if ((wonSent_ || lostSent_) && !rbShots_.empty() && !SDL_getenv("GD09_WINCHAIN_LEGACY")) {
        const float chain = rbEndChainMs_ >= 0 ? rbEndChainMs_ : 1000.0f;
        outroAtNs_ = (lostSent_ && failTicks_ ? failTicks_ : overNs_) + uint64_t(double(chain) * 1e6);
    }
    if ((wonSent_ || lostSent_) && !outroSent_ && !paused_ && now >= outroAtNs_) {
        outroSent_ = true;
        ui_->gameEvent("game_outro_complete");
        // RB: game_outro asks band_ui_sink sync_screen for the mode's win /
        // lose screen (ui/game.dta) [C data; the delay is GH2's: I].
        ui_->gameEvent("game_outro");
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
        // Audit 3 C: game.dta's LOSE_MUSIC_SLOW_SEC (2) is a beat delay:
        // the music winds down over 2 beats at the fail's tempo, then the
        // beatmatch pauses. GD09_LOSESLOW_LEGACY=1: 2 s.
        static const bool slowLegacy = SDL_getenv("GD09_LOSESLOW_LEGACY") != nullptr;
        float slowMs = kLoseSlowMs;
        if (!slowLegacy && song_) {
            const double tick = song_->tempo.msToTick(double(failMs_));
            slowMs = float(song_->tempo.tickToMs(tick + 2.0 * song_->tempo.division()) - double(failMs_));
            slowMs = std::clamp(slowMs, 200.0f, 4000.0f);
        }
        mixer_.setSpeed(std::max(0.0f, (slowMs - since) / slowMs));
        if (since >= slowMs) mixer_.setPaused(true);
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
    // gd09 C8: the Beatles' game over without the UI (a --song run has no
    // game panel, where updateSong sends it): won at the end, lost at the
    // fail. GD09_P9OVERNOUI_LEGACY=1: only with the UI.
    if (p9_ && !ui_ && !p9OverSent_ && mode_ != DevMode::Practice && !SDL_getenv("GD09_P9OVERNOUI_LEGACY")) {
        if (songLost()) p9OverSent_ = true, p9GameOver(false);
        else if (t >= song_->endMs) p9OverSent_ = true, p9GameOver(true);
    }
    drawSong(t);
    // A failed song closes a little after the fail (GH2's lose screen comes later).
    if (songLost() && failMs_ < -1e8f) failMs_ = t, failTicks_ = SDL_GetTicksNS();
    // Development aid: GD09_OUTRO_MS=<ms> keeps the song's end (won or lost) on screen that long.
    static const float outroDbg = SDL_getenv("GD09_OUTRO_MS") ? float(std::atof(SDL_getenv("GD09_OUTRO_MS"))) : -1.0f;
    const float outro = outroDbg >= 0 ? outroDbg : exploded_ && gh2 ? kExplodeOutroMs : kOutroMs;
    if (!paused_ && mode_ != DevMode::Practice && (t > song_->endMs + outro || (songLost() && t > failMs_ + (outroDbg >= 0 ? outroDbg : 3000.0f)))) endSong();
}

// GD09_KEYS's device items (a real key, the mouse, GD09_VIRTUAL_PAD's
// buttons and axes) go in as their devices' events; false for a plain menu
// button item (kPad_*), which the caller sends.
bool App::injectDeviceKey(const MenuKeys::Key& k) {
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
            SDL_Log("GD09_KEYS: a \"j\" item needs GD09_VIRTUAL_PAD");
    } else if (k.padButton >= 0) {
        if (SDL_Joystick* j = virtualPad_ ? SDL_GetJoystickFromID(virtualPad_) : nullptr) {
            // A controller whose d-pad is a hat (the Rock Band guitar's
            // strum bar, GD09_VIRTUAL_PAD=1bad:0002:rbguitar): jdpup /
            // jdpdown / jdpleft / jdpright move hat 0 (C14).
            Uint8 hat = 0;
            switch (k.padButton) {
            case SDL_GAMEPAD_BUTTON_DPAD_UP: hat = SDL_HAT_UP; break;
            case SDL_GAMEPAD_BUTTON_DPAD_DOWN: hat = SDL_HAT_DOWN; break;
            case SDL_GAMEPAD_BUTTON_DPAD_LEFT: hat = SDL_HAT_LEFT; break;
            case SDL_GAMEPAD_BUTTON_DPAD_RIGHT: hat = SDL_HAT_RIGHT; break;
            default: break;
            }
            if (hat && SDL_GetNumJoystickHats(j) > 0) SDL_SetJoystickVirtualHat(j, 0, k.edge > 0 ? hat : SDL_HAT_CENTERED);
            else SDL_SetJoystickVirtualButton(j, k.padButton, k.edge > 0);
        } else
            SDL_Log("GD09_KEYS: a \"j\" item needs GD09_VIRTUAL_PAD");
    } else {
        return false;
    }
    return true;
}

// C15: the menus' frame while a modal movie plays (the boot's intro,
// attract videos): GD09_KEYS keeps its wall clock (a plain Start / Confirm /
// Back item skips the movie, as intro_movie_panel's BUTTON_DOWN_MSG and the
// player's own keys do; key and pad items reach the player as events) and
// GD09_SCREENSHOT_AT's wall-clock shots are taken of the movie (they were
// re-armed in movie time, and overwrote the boot cards' shots of the same
// names: audit a2's "no boot cards"). GD09_MOVIETICK_LEGACY=1: neither.
int App::movieTick() {
    const double now = double(SDL_GetTicksNS()) / 1e6 - uiStartMs_;
    int r = 0;
    for (const MenuKeys::Key& k : menuKeys_.due(now)) {
        if (k.mouse == 2) {
            r |= kMovieTickSkip;
            continue;
        }
        if (injectDeviceKey(k)) continue;
        if (k.edge >= 0 && (k.button == ui::kPad_Start || k.button == ui::kPad_X || k.button == ui::kPad_Tri)) r |= kMovieTickSkip;
    }
    if (captureMenuScreenshot(canvas_, now, -1e9)) r |= kMovieTickQuit;
    return r;
}

// One frame with GH2's menus: the scripted keys, the UI's update (which
// may start or end the song), the song's rules, then the UI's drawing (the
// track and HUD are its game panels).
void App::frameUi() {
    const double now = double(SDL_GetTicksNS()) / 1e6 - uiStartMs_;
    pollMusic();
    updateCursor();
    actions_.clear();
    input_.poll(SDL_GetTicksNS(), actions_);
    for (const InputEvent& a : actions_) handleAction(a);
    for (const MenuKeys::Key& k : menuKeys_.due(now)) {
        if (injectDeviceKey(k)) continue;
        if (k.edge >= 0) ui_->buttonDown(k.button, k.player);
        if (k.edge <= 0) ui_->buttonUp(k.button, k.player);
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
    // C37 (GAP-013): GD09_HITCHLOG=<ms> splits a long menu frame into the
    // UI's update and its draw.
    static const int hitchSplitMs = SDL_getenv("GD09_HITCHLOG") ? std::atoi(SDL_getenv("GD09_HITCHLOG")) : 0;
    const uint64_t updStart = SDL_GetTicksNS();
    ui_->update();
    const uint64_t updNs = SDL_GetTicksNS() - updStart;
    if (hitchSplitMs > 0 && updNs > uint64_t(hitchSplitMs) * 500'000ull) SDL_Log("hitch: ui update %.1f ms on %s", double(updNs) / 1e6, ui_->currentScreen().c_str());
    if (!running_) return;
    // The menus get the guitar's green / red as Confirm / Back when no song is being played.
    // (Each mode's game_screen: modes.dta's quick play / career, practice, the tutorials.)
    const std::string screen = ui_->currentScreen();
    input_.setInGame(player_ && begun_ && !paused_ && (screen == "game_screen" || screen == "practice_game_screen" || screen == "tut_script_screen"));
    input_.setOnePlayerSong(player_ && !player2_ && seats_.size() <= 1);  // D34: every device plays it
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
            if (const char* l = SDL_getenv("GD09_UILOG"); l && *l && *l != '0')
                SDL_Log("ui: menu backdrop warmed in %.1f ms", double(SDL_GetTicksNS() - t0) / 1e6);
        }
    }
    const uint64_t drawStart = SDL_GetTicksNS();
    const int uploadsBefore = gpuUploads() + (ui_->sceneCache() && ui_->sceneCache() != sceneCache_.get() ? ui_->sceneCache()->uploads() : 0);
    ui_->draw();
    if (hitchSplitMs > 0 && SDL_GetTicksNS() - drawStart > uint64_t(hitchSplitMs) * 500'000ull)
        SDL_Log("hitch: ui draw %.1f ms on %s, %d GPU uploads", double(SDL_GetTicksNS() - drawStart) / 1e6, ui_->currentScreen().c_str(),
                gpuUploads() + (ui_->sceneCache() && ui_->sceneCache() != sceneCache_.get() ? ui_->sceneCache()->uploads() : 0) - uploadsBefore);
    drawTouchButtons();
    drawFpsCounter();
    drawBackendLabel();
    shootScreens();
    // GD09_SCREENSHOT_AT: wall-clock ms in the menus, "s<ms>" song times.
    if (captureMenuScreenshot(canvas_, now, player_ && begun_ ? double(lastT_) : -1e9)) running_ = false;
    canvas_.end();
}

// Development aid: GD09_SHOTS=<dir> (or the walk test's GD09_WALK_SHOTS)
// saves each screen the menus reach, once settled, as <dir>/NN_<screen>.bmp.
void App::shootScreens() {
    const char* dir = SDL_getenv("GD09_WALK_SHOTS");
    if (!dir) dir = SDL_getenv("GD09_SHOTS");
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
    practiceSpeed_ = std::clamp(setup.practiceSpeed, 0.1f, 1.0f);
    practiceStartTick_ = setup.practiceStartTick, practiceEndTick_ = setup.practiceEndTick;
    bandOutfit_ = setup.outfit, bandGuitar_ = setup.guitar, bandSkin_ = setup.skin;
    encoreCheck_ = setup.encoreCheck, encoreFx_ = setup.encoreFx, campaignFinal_ = setup.campaignFinal;
    // Enhanced Options > Autoplay (as --autoplay).
    const bool autoplay = setup.autoplay || options_.autoplay || envOn("GD09_AUTOPLAY") || (walk_ && walk_->autoplay()) || enhancedValue("autoplay") == "on";
    // The mode and the players (docs/multiplayer.md).
    mode_ = setup.numPlayers > 1 ? modeOf(setup.mode) : setup.mode == "practice" ? DevMode::Practice : DevMode::Single;
    if (twoPlayers(mode_) != (setup.numPlayers > 1)) mode_ = DevMode::Single;
    difficulties_ = {std::clamp(setup.difficulty, 0, kDifficultyCount - 1), std::clamp(setup.difficulties[1], 0, kDifficultyCount - 1)};
    parts_ = setup.parts;
    pads_ = setup.pads;
    rbBandSetup_ = setup.rbBand;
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

const scene::CamShot* App::forcedShot(const std::string& spec) const {
    if (!venue_) return nullptr;
    if (spec.empty() || spec[0] != '#') return venue_->find<scene::CamShot>(spec);
    std::vector<scene::BandCamShot*> shots = venue_->all<scene::BandCamShot>();
    // #crowdN: the N-th of those with a crowd (the rb_crowd walk).
    const bool crowd = spec.rfind("#crowd", 0) == 0;
    if (crowd) shots.erase(std::remove_if(shots.begin(), shots.end(), [](const scene::BandCamShot* s) { return s->crowd.empty(); }), shots.end());
    if (shots.empty()) return nullptr;
    std::sort(shots.begin(), shots.end(), [](const scene::BandCamShot* a, const scene::BandCamShot* b) { return a->name < b->name; });
    return shots[size_t(std::max(0, std::atoi(spec.c_str() + (crowd ? 6 : 1)))) % shots.size()];
}

// frame_spike:<tag>:<frames>: for each mark `tag`, the longest frame of
// the `frames` after it against the median frame of the run's frames from
// the first such mark on (x10, an integer). With several marks the median
// of their windows' ratios (one slow frame from the machine's load does not
// decide); "<tag>!" takes the largest instead.
int App::frameSpikeRatio(const std::string& spec) const {
    const size_t c = spec.find(':');
    std::string tag = spec.substr(0, c);
    const bool worst = !tag.empty() && tag.back() == '!';
    if (worst) tag.pop_back();
    const size_t window = c == std::string::npos ? 60 : size_t(std::max(1, std::atoi(spec.c_str() + c + 1)));
    size_t first = frameWorkMs_.size();
    for (const auto& m : frameMarks_)
        if (m.second == tag) first = std::min(first, m.first);
    if (first >= frameWorkMs_.size()) return -1;
    std::vector<float> all(frameWorkMs_.begin() + std::ptrdiff_t(first), frameWorkMs_.end());
    std::nth_element(all.begin(), all.begin() + std::ptrdiff_t(all.size() / 2), all.end());
    const float median = std::max(0.05f, all[all.size() / 2]);
    std::vector<float> ratios;
    for (const auto& m : frameMarks_) {
        if (m.second != tag) continue;
        float mx = 0;
        for (size_t f = m.first; f < std::min(frameWorkMs_.size(), m.first + window); ++f) mx = std::max(mx, frameWorkMs_[f]);
        ratios.push_back(mx / median);
    }
    std::sort(ratios.begin(), ratios.end());
    const float r = worst ? ratios.back() : ratios[ratios.size() / 2];
    SDL_Log("frames: %s: %zu marks, median frame %.2f ms, window max / median: median %.1f, largest %.1f", tag.c_str(), ratios.size(),
            double(median), double(ratios[ratios.size() / 2]), double(ratios.back()));
    return int(std::lround(r * 10));
}

// GD09-073: the world's textures and meshes (the venue and its proxies,
// the band, the crowd) and the track's and the HUD's go to the GPU while
// the song loads, not on the frame that first draws each: that frame
// stalled (a stutter as the song starts, and at a camera cut showing parts
// of the venue not seen yet). The 360 has every texture in memory once the
// milo is loaded [I]. GD09_WARM_LEGACY=1: as before (each on its first draw).
void App::warmWorld() {
    if (SDL_getenv("GD09_WARM_LEGACY")) return;
    const uint64_t t0 = SDL_GetTicksNS();
    const int before = gpuUploads();
    auto warm = [](gfx::SceneCache& c) {
        return [&c](scene::Object& o) {
            if (const auto* t = o.as<scene::Tex>()) c.texture(t);
            else if (const auto* m = o.as<scene::Mesh>()) c.mesh(m);
        };
    };
    if (venueCache_) {
        auto w = warm(*venueCache_);
        if (venue_) venue_->forEach(w);
        if (band_)
            for (const auto& m : band_->members()) {
                if (m->character) m->character->forEachObject(w);
                for (const auto& [name, fx] : m->fx)
                    if (fx && fx->milo) fx->milo->root().forEach(w);
            }
        if (world_)
            for (const Crowd::State& st : world_->crowd().crowds())
                for (const auto& a : st.archetypes)
                    if (a.actor && a.actor->character) a.actor->character->forEachObject(w);
    }
    if (sceneCache_ && milos_) {
        auto w = warm(*sceneCache_);
        milos_->forEachMilo([&](scene::Milo& m) { m.root().forEach(w); });
    }
    if (const int n = gpuUploads() - before; n > 0 && envOn("GD09_UILOG"))
        SDL_Log("world warmed: %d textures and meshes to the GPU in %.1f ms", n, double(SDL_GetTicksNS() - t0) / 1e6);
}

int App::gameCounter(int player, const std::string& key) const {
    if (key == "missing_shaders") return gfx::shaderaudit::count();
    // Textures and meshes sent to the GPU since the song began (warmWorld: none).
    if (key == "song_gpu_uploads") return uploadsAtBegin_ < 0 ? -1 : gpuUploads() - uploadsAtBegin_;
    if (key == "music_plays") return musicPlays_;
    // GD09-073's Overdrive walks.
    if (key == "vocal_od_active") return vocal_ && vocal_->overdriveActive() ? 1 : 0;
    if (key == "vocal_od_meter_pct") return vocal_ ? int(std::lround(vocal_->overdriveMeter() * 100)) : -1;
    if (key == "vocal_freestyle") return vocal_ && vocal_->inFreestyle(lastT_) ? 1 : 0;
    if (key == "fills_deployed") return rbBonus_ ? rbBonus_->fillsDeployed() : 0;
    if (key == "rb_crowd_fx_triggers") return rbHud_ ? rbHud_->crowdMeterTriggers() : 0;
    if (key.rfind("frame_marks:", 0) == 0) {
        int n = 0;
        for (const auto& m : frameMarks_) n += m.second == key.substr(12);
        return n;
    }
    if (key.rfind("frame_spike:", 0) == 0) return frameSpikeRatio(key.substr(12));  // draws without their shader (render/device.h)
    // The world's pacing (render/post_fx.h hold): worlds drawn, frames shown again, the PostProc's emulate_fps.
    if (key == "world_draws") return const_cast<Canvas&>(canvas_).renderer().post().worldDraws();
    if (key == "world_holds") return const_cast<Canvas&>(canvas_).renderer().post().worldHolds();
    if (key == "world_emulate_fps") return int(std::lround(const_cast<Canvas&>(canvas_).renderer().post().selected().emulateFps));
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
    // GD09-069: SpotlightDrawer proxies (the stage fog) found / left in the venue's draw list.
    if (key == "venue_sd_proxies") return venueView_ ? venueView_->spotlightDrawerProxies() : -1;
    if (key == "venue_sd_proxies_listed") return venueView_ ? venueView_->spotlightDrawerProxiesListed() : -1;
    // GD09-093: RB's volume beams drawn this frame, and (GD09_BEAM_PROBE=1)
    // the pixels the beam composite adds to (-1: not measured).
    if (key == "rb_beams_drawn") return venueView_ ? venueView_->spotlights().rbBeamsDrawn() : -1;
    if (key == "rb_beam_pixels") return venueView_ ? int(venueView_->spotlights().beamPixels()) : -1;
    // GD09-090: a venue milo's particles ("parts_started:<milo path part>",
    // parts_alive, parts_drawn); the world's EventAnim triggers fired.
    for (const char* k : {"parts_started:", "parts_alive:", "parts_drawn:"})
        if (key.rfind(k, 0) == 0) {
            if (!venueView_) return -1;
            const VenueView::PartProbe p = venueView_->particleProbe(key.substr(std::strlen(k)));
            if (p.systems == 0) return -1;
            return k[6] == 's' ? int(std::min<long long>(p.started, 1 << 30)) : k[6] == 'a' ? p.alive : p.drawn;
        }
    if (key == "world_eventanim_triggers") return world_ ? world_->stats().eventAnimTriggers : -1;
    // Rock Band (wave 02): the vocals, the band on stage, the part played.
    if (key == "vocal_notes_drawn") return vocalView_.notesDrawn();
    if (key == "vocal_lyrics_drawn") return vocalView_.lyricsDrawn();
    if (key == "vocal_score") return vocal_ ? vocal_->score() : 0;
    if (key == "vocal_phrases_rated") return vocal_ ? vocal_->phrasesRated(VocalPlayer::Rating::Awful) : 0;
    if (key == "band_members") return band_ ? int(band_->members().size()) : 0;
    if (key.rfind("band_piece:", 0) == 0) {  // GD09-072: the members built with that outfit piece (char/.../<piece>.milo_xbox)
        int n = 0;
        if (band_)
            for (const auto& m : band_->members())
                for (const std::string& p : m->pieces) n += p.find("/" + key.substr(11) + ".milo") != std::string::npos;
        return n;
    }
    if (key.rfind("band_bone:", 0) == 0) {  // GD09-084: band_bone:<slot>:<bone>:<axis 0..2>: the bone's local position x 1000 (the deform)
        const std::string rest = key.substr(10);
        const size_t a = rest.find(':'), b = rest.rfind(':');
        if (band_ && a != std::string::npos && b > a)
            for (const auto& m : band_->members())
                if (m->slot == rest.substr(0, a) && m->character) {
                    chr::Skeleton& sk = m->character->skeleton();
                    const std::string bone = rest.substr(a + 1, b - a - 1);
                    int i = sk.find(bone + ".trans");
                    if (i < 0) i = sk.find(bone + ".mesh");
                    if (i >= 0) return int(std::lround(sk.local(i).pos[size_t(std::clamp(std::atoi(rest.c_str() + b + 1), 0, 2))] * 1000));
                }
        return -999999;
    }
    if (key.rfind("band_piece_suffix:", 0) == 0) {  // GD09-083: the members built with a piece whose name ends so (the venue's drum kit)
        int n = 0;
        if (band_)
            for (const auto& m : band_->members())
                for (const std::string& p : m->pieces) n += p.find(key.substr(18) + ".milo") != std::string::npos;
        return n;
    }
    if (key.rfind("band_patch:", 0) == 0) {  // GD09-084 (rb_tattoo): band_patch:<slot>:<location> the layers, band_patch:<slot>:<tex>:<x>:<y> its texture's rgb
        std::vector<std::string> f;
        for (size_t a = 11, b; a <= key.size(); a = b + 1) {
            b = key.find(':', a);
            if (b == std::string::npos) b = key.size();
            f.push_back(key.substr(a, b - a));
        }
        if (band_ && f.size() >= 2)
            for (const auto& m : band_->members())
                if (m->slot == f[0] && m->character) {
                    if (f.size() == 2) {
                        auto it = m->character->patches.find(f[1]);
                        return it == m->character->patches.end() ? 0 : int(it->second.size());
                    }
                    if (f.size() < 4) return -1;
                    SDL_Surface* sf = gfx::CharSkin::readAny(*m->character, f[1]);
                    if (!sf) return -1;
                    const int x = std::atoi(f[2].c_str()), y = std::atoi(f[3].c_str());
                    int rgb = -1;
                    if (x >= 0 && y >= 0 && x < sf->w && y < sf->h) {
                        const uint8_t* p = static_cast<const uint8_t*>(sf->pixels) + y * sf->pitch + x * 4;
                        rgb = (p[0] << 16) | (p[1] << 8) | p[2];
                    }
                    SDL_DestroySurface(sf);
                    return rgb;
                }
        return -1;
    }
    if (key.rfind("band_slot_piece:", 0) == 0) {  // GD09-082: the member in a venue slot (player_guitar0...) built with that outfit piece
        const std::string rest = key.substr(16);
        const size_t c = rest.find(':');
        int n = 0;
        if (band_ && c != std::string::npos)
            for (const auto& m : band_->members())
                if (m->slot == rest.substr(0, c))
                    for (const std::string& p : m->pieces) n += p.find("/" + rest.substr(c + 1) + ".milo") != std::string::npos;
        return n;
    }
    if (key.rfind("band_flags:", 0) == 0) {  // GD09-072: the members whose play flags hold all of these (the attitude kGenre*)
        const uint32_t want = uint32_t(std::stoul(key.substr(11)));
        int n = 0;
        if (band_)
            for (const auto& m : band_->members()) n += (m->rbFlags & want) == want;
        return n;
    }
    if (key == "crowd_drawn") return venueView_ ? venueView_->crowdView().charactersDrawn() : 0;
    if (key == "band_meshes") return venueView_ ? venueView_->bandView().meshesDrawn() : 0;
    // C25: the venue's TexRenderers drawing a member (video_03's screens) and their lit samples.
    if (key == "venue_texrenderers") return venueView_ ? venueView_->texRenderers() : 0;
    if (key == "venue_texrender_lit") return venueView_ ? venueView_->texRenderLitSamples() : 0;
    if (key == "score") return player_ ? player_->score() : 0;
    if (key == "part_vocals") return parts_[0] == "vocals" ? 1 : 0;
    if (key == "rb_track_frames") return rbTrackFrames_;
    if (key == "rb_intro_shots") return int(rbIntroChain_.size());
    if (key == "rb_intro_errors") return rbIntroErrors(true);
    // GD09-107 (rbCamSimRun).
    if (key == "rb_camsim") return const_cast<App*>(this)->rbCamSimRun();  // a walk step, run once
    if (key == "rb_camsim_max_hold_ms") return int(rbCamSim_.maxHoldMs);
    if (key == "rb_camsim_max_past_end_ms") return int(rbCamSim_.maxPastEndMs);
    if (key == "rb_camsim_directed_past_end_ms") return int(rbCamSim_.maxDirectedPastEndMs);
    if (key == "rb_camsim_disabled_picks") return rbCamSim_.disabledPicks;
    if (key == "rb_cut_aim_checks") return rbAimChecks_;
    if (key == "rb_cut_aim_max_deg") return int(std::ceil(rbAimMaxDeg_));
    if (key == "rb_cut_aim_off") return rbAimOff_;
    if (key == "rb_camsim_directed_late") return rbCamSim_.directed - rbCamSim_.directedOnTime;
    // GD09-070 / GD09-071 (rbProbes).
    if (key == "meter_frames") return rbProbe_.meterFrames;
    if (key == "meter_jumps") return rbProbe_.meterJumps;
    if (key == "meter_flickers") return rbProbe_.meterFlickers;
    if (key == "rb_star_tails") return rbProbe_.starTails;
    if (key == "rb_star_tails_wrong") return rbProbe_.starTailsWrong;
    if (key == "star_tail_px") return rbProbe_.tailPx;
    if (key == "star_tail_chroma_pct") return rbProbe_.tailChromaPct;
    if (key == "crowd_px") return rbProbe_.crowdPx;
    if (key == "crowd_px_max") return rbProbe_.crowdPxMax;
    if (key == "crowd_chars_max") return rbProbe_.crowdCharsMax;
    if (key == "crowd_probes") return rbProbe_.crowdProbes;
    if (key == "crowd_clips") {
        int n = 0;
        if (world_)
            for (const Crowd::State& st : world_->crowd().crowds())
                for (const auto& a : st.archetypes) n += a.actor ? a.actor->clipsStarted : 0;
        return n;
    }
    if (key == "rb_track_order_errors") return rbProbe_.trackOrderErrors;
    if (key == "rb_track_order_parts") return rbProbe_.trackOrderParts;
    if (key == "rb_hud_order_inversions") return rbProbe_.hudOrderInversions;
    if (key == "rb_hud_order_dirs") return rbProbe_.hudOrderDirs;
    if (key == "rb_hud_probes") return rbHudProbes_;
    if (key == "rb_nowbar_gem_px") return rbNowBarGemPx_;
    if (key == "rb_nowbar_cover_pct") return rbNowBarCoverPct_;
    if (key == "rb_hud_boxes") return rbHudBoxes_;
    if (key == "rb_hud_box_err_px") return rbHudBoxErrPx_;
    if (key == "rb_hud_value_errors") return rbHudValueErrors_;
    // GD09-045: the fret board's effects (render/rb_track_view.h FxStats).
    if (key == "rb_fx_hits") return RbTrackView::fxStats().hits;
    if (key == "rb_fx_hits_no_flame") return RbTrackView::fxStats().hitsNoFx;
    if (key == "rb_fx_hits_seen") return RbTrackView::fxStats().hitsSeen;
    if (key == "rb_fx_solo_starts") return RbTrackView::fxStats().soloStarts;
    if (key == "rb_fx_kicks") return RbTrackView::fxStats().kicks;
    if (key == "rb_fx_solo_notes") return RbTrackView::fxStats().soloNotes;
    if (key == "rb_fx_super_streaks") return RbTrackView::fxStats().superStreaks;
    if (key == "rb_fx_kick_triggers") return RbTrackView::fxStats().kickTriggers;
    if (key == "rb_fx_hits_unseen_pct") {
        const auto& f = RbTrackView::fxStats();
        const int n = f.hitsSeen + f.hitsUnseen;
        if (SDL_getenv("GD09_FXLOG") || walk_) SDL_Log("smasher fx: %d hits, %d seen drawn within 100 ms, %d not; %ld particles drawn", f.hits, f.hitsSeen, f.hitsUnseen, f.fxParticlesDrawn);
        return n ? int(std::lround(100.0 * f.hitsUnseen / n)) : 100;
    }
    if (key == "rb_fx_deploys") return RbTrackView::fxStats().deploys;
    if (key == "rb_fx_deploys_no_visual") return RbTrackView::fxStats().deploysNoFx;
    if (key == "rb_fx_glows") return RbTrackView::fxStats().glows;
    if (key == "rb_fx_burns") return RbTrackView::fxStats().burns;
    if (key == "song_loads") return songLoads_;
    if (key == "menu_movie_frames") return menuMovie_.framesShown();
    if (key == "tex_movie_frames") return texMovie_.framesShown();
    if (key == "menu_venue_sounds") return menuVenueSounds_;
    if (key == "ms_per_beat") return song_ && song_->beats.size() > 1 ? int((song_->beats.back().ms - song_->beats.front().ms) / float(song_->beats.size() - 1)) : 500;
    if (key == "band_players") return 1 + int(seats_.size());
    if (key == "unison_bonuses") return unisonBonuses_;
    if (key == "band_saves") return saves_;
    if (key == "band_score") {
        int sc = player_ ? player_->score() : 0;
        for (const RbSeat& st : seats_) sc += st.player ? st.player->score() : 0;
        return sc;
    }
    if (key == "solos_done") return rbBonus_ ? rbBonus_->solosDone() : 0;
    if (key == "solo_bonus") return rbBonus_ ? rbBonus_->bonusTotal() : 0;
    if (key == "fills_shown") return rbBonus_ ? rbBonus_->fillsShown() : 0;
    if (key == "fills_deployed") return rbBonus_ ? rbBonus_->fillsDeployed() : 0;
    if (key == "coda_pot") return rbBonus_ ? rbBonus_->codaPot() : 0;
    if (key == "stars") return player_ ? rbStars(player_.get()) : 0;
    if (key == "part_drum") return parts_[0] == "drum" ? 1 : 0;
    if (key == "vocal_harmony") return harmony_ ? 1 : 0;  // C13: player 0 sings the harmonies
    // Card C8's part walks: the part and difficulty the song was loaded with.
    if (key.rfind("part_is_", 0) == 0) return player_ && parts_[0] == key.substr(8) ? 1 : 0;
    if (key == "difficulty") return player_ ? difficulties_[0] : -1;
    const int p = std::clamp(player, 0, 1);
    if (key == "sp_phrases") return spPhrases_[p];
    if (key == "sp_started") return spStarted_[p];
    if (key == "streaks_broken") return streaksBroken_[p];
    if (key == "gems") {
        const Player* pl = gamePlayer(p);
        return pl ? pl->countedGems() : 0;  // C37 (GAP-055): not the fills' gems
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
}

// The world: drawn into GH2's HDR buffer and post-processed (bloom, DOF,
// luminance map; render/post_fx.h), or straight to the screen with
// GD09_POST=0; the track and HUD then go on top, as GH2's final pass leaves
// them out. No venue yet: nothing is drawn and the frame is as before.
// The world frames' shots while a song is loaded, until 4 s into it.
void App::recordShotSpan() {
    if (!song_ || !director_ || !worldDraw_ || rbShotSpans_.size() > 64 || (begun_ && lastT_ > 4000)) return;
    const scene::CamShot* s = director_->shot();
    const std::string name = s ? s->name : "-";
    const float t = begun_ ? lastT_ : -1e9f;
    if (rbShotSpans_.empty() || rbShotSpans_.back().shot != name || rbShotSpans_.back().begun != begun_)
        rbShotSpans_.push_back({name, t, t, begun_, 0});
    rbShotSpans_.back().toMs = t, ++rbShotSpans_.back().frames;
}

// GD09-098: the song's start as RB's script runs it (worldbase.dta game
// start, game.dta pick_intro / intro_start): every world frame of the song
// before its clock reaches 0 shows the intro chain's shots in order (none
// other first: not the venue's load shot), each from its place in the chain
// (its start within 2 frames + 50 ms of the sum of the shots before it,
// duration_seconds = frames / 30 + 0.0425), the clock started at minus the
// chain's duration, and the first VENUE track shot at 0 or after.
int App::rbIntroErrors(bool print) const {
    int errors = 0;
    auto fail = [&](const std::string& why) {
        ++errors;
        if (print) SDL_Log("intro check: %s", why.c_str());
    };
    if (rbIntroChain_.empty()) return fail("no intro chain"), errors;
    double sum = 0;
    std::vector<double> starts;
    for (const scene::CamShot* c : rbIntroChain_) starts.push_back(rbIntroStartMs_ + sum * 1000.0), sum += c->lengthFrames() / 30.0 + 0.0425;
    if (std::fabs(rbIntroStartMs_ + sum * 1000.0) > 1.0) fail("the clock starts at " + std::to_string(rbIntroStartMs_) + " ms, not minus the chain");
    size_t k = 0;
    bool first = true;
    for (const ShotSpan& sp : rbShotSpans_) {
        if (print)
            SDL_Log("intro span: %s %s %.0f..%.0f ms, %d frames", sp.begun ? "song" : "before the clock", sp.shot.c_str(), double(sp.fromMs), double(sp.toMs), sp.frames);
        if (sp.begun && sp.fromMs >= -1.0f) break;  // the song proper
        if (!sp.begun) {
            if (sp.shot != rbIntroChain_.front()->name) fail("a frame before the clock shows " + sp.shot);
            first = false;
            continue;
        }
        if (first && sp.shot != rbIntroChain_.front()->name) fail("the song's first frame shows " + sp.shot);
        first = false;
        size_t at = k;
        while (at < rbIntroChain_.size() && rbIntroChain_[at]->name != sp.shot) ++at;
        if (at == rbIntroChain_.size()) {
            fail("the intro shows " + sp.shot + ", not in the chain");
            continue;
        }
        if (at < k) fail(sp.shot + " again after a later shot");
        if (at > k + 1) fail("the chain skipped a shot before " + sp.shot);
        const double tol = 2000.0 / 30.0 + 50.0;
        if (at > 0 && at != k && std::fabs(sp.fromMs - starts[at]) > tol)
            fail(sp.shot + " starts at " + std::to_string(int(sp.fromMs)) + " ms, its place in the chain " + std::to_string(int(starts[at])));
        k = at;
    }
    if (k + 1 != rbIntroChain_.size()) fail("the intro ended at shot " + std::to_string(k + 1) + " of " + std::to_string(rbIntroChain_.size()));
    if (print) SDL_Log("intro check: %zu shots, %.3f s, clock from %.0f ms: %d errors", rbIntroChain_.size(), sum, rbIntroStartMs_, errors);
    return errors;
}

void App::drawWorld() {
    // Development aid (C11): GD09_PERFLOG=1 logs each second the frames
    // shown (worlds drawn), the world's draw time (CPU) and the most crowd
    // characters drawn in a frame.
    struct Perf {
        App& app;
        uint64_t t0 = SDL_GetTicksNS();
        ~Perf() {
            static uint64_t win = 0, worldNs = 0;
            static int frames = 0, chars = 0;
            const uint64_t now = SDL_GetTicksNS();
            worldNs += now - t0, ++frames;
            if (app.venueView_) chars = std::max(chars, app.venueView_->crowdView().charactersDrawn());
            if (!win) win = now;
            if (now - win >= 1000000000ull) {
                SDL_Log("perf: t %.1f s shot %s: %.1f fps, world draw %.2f ms, crowd characters %d", double(app.lastT_) / 1000.0,
                        app.director_ && app.director_->shot() ? app.director_->shot()->name.c_str() : "-", double(frames) * 1e9 / double(now - win), double(worldNs) / 1e6 / frames, chars);
                win = now, worldNs = 0, frames = 0, chars = 0;
            }
        }
    };
    static const bool perfLog = envOn("GD09_PERFLOG");
    std::optional<Perf> perf;
    if (perfLog) perf.emplace(Perf{*this});
    // worldbase.dta's enter forces the intro shot as the game's world enters,
    // before its first frame [C data]: a song loaded, not begun yet, picks its
    // chain now (beginSong starts it again with the clock). The port drew
    // these frames from whatever shot the world had (GD09-098).
    if (song_ && pendingStream_ && !begun_ && !fastIntro_ && director_ && rbIntroChain_.empty() && !rbShots_.empty() &&
        mode_ != DevMode::Practice && !SDL_getenv("GD09_INTRO_LEGACY")) {
        rbIntroChain_ = rbIntroShots();
        director_->playSequence(rbIntroChain_);
        director_->update();
        if (venueView_ && director_->hasCamera()) venueView_->setCamera(director_->camera());
    }
    recordShotSpan();
    if (rbHudProbeDue_) rbHudProbe();  // under the frame, which the world then covers
    rbProbes();
    if (!worldDraw_) return;
    canvas_.flush();
    gfx::Renderer& r = canvas_.renderer();
    const float clear[4] = {0, 0, 0, 1};
    // RB2's shot postproc_overrides (video venues' vignette and film dust) go over the graded picture.
    auto overrides = [&] {
        if (venueView_ && director_) venueView_->drawPostOverrides(r, director_->shot());
    };
    if (r.post().hold()) return overrides();  // the world's frame rate (the PostProc's emulate_fps): the last picture again
    if (r.post().begin(clear)) {
        worldDraw_(r, true);
        r.post().end();
    } else {
        worldDraw_(r, false);
    }
    overrides();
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
        if (!p9SongId_.empty() && venue.rfind("p9:", 0) == 0) {
            // The Beatles' world (gd09 spec 2.2): the venue queue, the scene queue, chars.milo, the song milo.
            const p9::WorldPlan plan = p9::planWorld(*data_, p9Pref_, SDL_getenv("GD09_P9VENUE") ? SDL_getenv("GD09_P9VENUE") : "");
            std::vector<std::string> roots = plan.paths;
            const std::string songMilo = p9::songMiloPath(*data_, p9SongId_);
            if (!songMilo.empty()) roots.push_back(songMilo);
            venue_ = std::make_unique<Venue>(*data_, plan.venue, roots, ui_ ? ui_->interp().language : std::string("eng"));
            const scene::Milo* sm = nullptr;
            for (const auto& p : venue_->parts())
                if (p.path == songMilo) sm = p.milo;
            p9_ = std::make_unique<p9::Director>(*venue_, sm, p9Pref_, plan);
            // gd09 C7 (r5 spec 2.4): the members' song.anim keys go to the band.
            p9_->onKey = [this](const std::string& prop, const std::string& sym, float v) {
                if (band_) band_->p9Key(prop, sym, v);
            };
            // r5 spec 6.1 step 3: reset the previous trigger (its anims
            // stopped [I]), fire <trigger>.trig of the new current dir.
            p9_->onTrigger = [this](const scene::Directory* dir, const std::string& trig, const std::string& reset, const scene::Directory* resetDir) {
                if (!world_) return;
                // gd09 C16 (r9 1.2): the lookup also reaches the dir's sub-files
                // (abbeyroad01default -> abbeyroad01.milo's keyboard_organ.trig).
                // GD09_P9TRIGSUB_LEGACY=1: the dir and its inline sub-dirs only.
                static const bool subLegacy = SDL_getenv("GD09_P9TRIGSUB_LEGACY") != nullptr;
                auto findTrig = [this](const scene::Directory* d, const std::string& n) -> const scene::EventTrigger* {
                    if (!subLegacy && p9_) return p9_->findTrig(d, n);
                    const scene::EventTrigger* t = nullptr;
                    if (d)
                        d->forEach([&](scene::Object& o) {
                            if (!t && o.name == n) t = o.as<scene::EventTrigger>();
                        });
                    return t;
                };
                if (!reset.empty())
                    if (const scene::EventTrigger* r = findTrig(resetDir, reset))
                        for (const auto& a : r->anims)
                            if (const scene::Object* o = venue_->find(a.anim)) world_->stopAnimation(o);
                const scene::EventTrigger* t = findTrig(dir, trig);
                if (t) world_->trigger(t);
                if (SDL_getenv("GD09_SHOTLOG")) SDL_Log("p9: scenetrigger fire %s in %s: %s", trig.c_str(), dir ? dir->name.c_str() : "-", t ? "fired" : "not found");
            };
            // gd09 C23 (r15 4.2): the start trigger fired at once when the dir
            // becomes current (the previous one reset first); false while
            // there is no world (the initial dir: at the first update).
            p9_->onStartTrigger = [this](const scene::EventTrigger* fire, const scene::EventTrigger* reset) {
                if (!world_ || !venue_) return false;
                if (reset)
                    for (const auto& a : reset->anims) {
                        const scene::Object* o = reset->dir ? reset->dir->resolve(a.anim) : nullptr;
                        if (!o) o = venue_->find(a.anim);
                        if (o) world_->stopAnimation(o);
                    }
                if (fire) world_->trigger(fire);
                if (SDL_getenv("GD09_SHOTLOG"))
                    SDL_Log("p9: start trigger %s (reset %s) fired at once", fire ? fire->name.c_str() : "-", reset ? reset->name.c_str() : "-");
                return true;
            };
            SDL_Log("p9: %s world: %zu milos (%s)", plan.venue.c_str(), venue_->parts().size(), p9SongId_.c_str());
        } else
        venue_ = std::make_unique<Venue>(*data_, venue, variant, ui_ ? ui_->interp().language : std::string("eng"));
        for (const auto& p : venue_->problems()) SDL_Log("venue: %s", p.c_str());
        const DataNode* objects = ui_ && ui_->bootTree() ? ui_->bootTree()->find("objects") : nullptr;
        // C30 (GAP-023): the intro category before this world's scripts run.
        rbIntroCatAtLoad_ = ui_ ? gameCfgValue(*ui_, "intro_category").str() : std::string();
        world_ = std::make_unique<World>(*venue_, ui_ ? &ui_->interp() : nullptr, objects);
        // C11: the gd09 crowd's tempo (spec r5 7.2: load_tempo <P9SongPref tempo>).
        if (venue.rfind("p9:", 0) == 0) world_->crowd().loadTempo(p9Pref_.tempo);
        world_->onSound = [this](const std::string& name) {
            if (songLoads_ == 0) ++menuVenueSounds_;  // before the first song: only the backdrop's world
            recordSfx(name);
        };
        if (synth_) {
            world_->setSynth(synth_.get());
            // The venue bank's samples decode now, not at their first cue.
            for (const auto& p : venue_->parts()) synth_->preload(p.milo->root());
        }
        venueCache_ = std::make_unique<gfx::SceneCache>(canvas_.renderer().device());
        venueView_ = std::make_unique<VenueView>(*world_, *venueCache_);
        // gd09 spec 2.4: only the current venue dir (dreamscape: and the
        // greenscreen backdrop under a scene) draws. GD09_P9DRAWALL_LEGACY=1: every dir.
        if (p9_ && !SDL_getenv("GD09_P9DRAWALL_LEGACY"))
            venueView_->setPartFilter([this](const scene::Directory* d) { return !p9_ || p9_->drawsPart(d); });
        // RB2's venue labels (the intro's name cards): laid out with the UI's
        // styles (BandLabel types bipolar_zon / instrument_icons_zon), the
        // text the venue's scripts set. GD09_VENUE_LABELS=0: not drawn.
        venueLabels_.reset();
        if (!(SDL_getenv("GD09_VENUE_LABELS") && *SDL_getenv("GD09_VENUE_LABELS") == '0')) {
            if (ui_ && ui_->sceneCache()) {
                venueLabels_ = std::make_unique<gfx::UiView>(*data_, ui_->library(), ui_->styles(), ui_->locale(), *ui_->sceneCache());
            } else {
                // --song without the menus: the UI's resources of our own.
                try {
                    if (!labelLib_) {
                        labelLib_ = std::make_unique<scene::MiloLibrary>(*data_);
                        labelStyles_ = std::make_unique<scene::UiStyles>();
                        labelStyles_->load(*data_);
                        labelLocale_ = std::make_unique<scene::Locale>();
                        labelLocale_->load(*data_, ui::systemLanguage());
                    }
                    venueLabels_ = std::make_unique<gfx::UiView>(*data_, *labelLib_, *labelStyles_, *labelLocale_, *venueCache_);
                } catch (const std::exception& e) {
                    SDL_Log("venue labels: %s", e.what());
                }
            }
        }
        if (venueLabels_) {
            venueView_->setLabelDrawer([this](gfx::MaterialRenderer& mr, const scene::BandLabel& l, const scene::Xfm& w, bool hdr) {
                if (!venueLabels_) return;
                const std::string* s = world_ ? world_->labelText(&l) : nullptr;
                const std::string str = s ? *s : rbVenueLabelText(l);
                static const bool labelLog = SDL_getenv("GD09_LABELLOG") != nullptr;
                static int n = 0;
                if (labelLog && ++n % 30 == 0)
                    SDL_Log("venue label %s '%s' at %.1f %.1f %.1f x %.2f %.2f %.2f, camera %.1f %.1f %.1f", l.name.c_str(), str.c_str(), double(w.pos[0]), double(w.pos[1]),
                            double(w.pos[2]), double(w.rot[0]), double(w.rot[4]), double(w.rot[8]), double(venueView_->camera().world.m[12]),
                            double(venueView_->camera().world.m[13]), double(venueView_->camera().world.m[14]));
                venueLabels_->drawVenueLabel(mr, l, str, w, hdr);
            });
        }
        lighting_ = std::make_unique<LightPresets>(*world_);
        director_ = std::make_unique<CameraDirector>(*world_);
        // The crowd: each shot's crowd3d / rotate (game/crowd.h), and its audio.
        // Every BandCamShot's targets as it starts (the VENUE track's picks, the
        // intro chain's shots, the scripts' force_shot): RB 0x822D8108. The
        // port applied them to the VENUE track's picks only: the intro's
        // guitarist did not play intro_guitar nor freeze (GD09-098).
        director_->onShotStarted = [this](const scene::CamShot& s) {
            world_->crowd().startShot(&s);
            // band_objects.dta's BandCamShot start_shot: lighting_override
            // forces [lighting_preset], else {$world set_lighting
            // [lighting_category] () FALSE} [C data]. With the menus the
            // script does it; `--song` runs (no band_objects.dta in the
            // world's types) did not: the intro (coop_intro_match_*:
            // override 1, category INTRO) kept the venue's unlit base
            // lights. GD09_SHOTLIGHT_LEGACY=1: as before.
            if (!ui_ && lighting_ && dynamic_cast<const scene::BandCamShot*>(&s) && !camLegacy("GD09_SHOTLIGHT_LEGACY")) {
                const std::string o = s.flag("lighting_override");
                if (!o.empty() && o != "0" && o != "FALSE") {
                    const std::string preset = s.flag("lighting_preset"), cat = s.flag("lighting_category");
                    const scene::LightPreset* fp = nullptr;
                    if (!preset.empty() && venue_)
                        for (const scene::LightPreset* c : venue_->all<scene::LightPreset>())
                            if (c->name == preset) fp = c;
                    if (fp) {
                        lighting_->start(fp);
                    } else if (!cat.empty()) {
                        const std::vector<std::string> none;
                        lighting_->setLighting({cat}, &none, false);
                    }
                    if (SDL_getenv("GD09_SHOTLOG")) SDL_Log("shot %s: lighting override, preset '%s' category '%s'", s.name.c_str(), preset.c_str(), cat.c_str());
                }
            }
            if (SDL_getenv("GD09_SHOTLOG")) SDL_Log("shot started %s at %.0f ms (band %d), PostProc %s", s.name.c_str(), double(lastT_), band_ ? 1 : 0, director_->postProc() ? director_->postProc()->name.c_str() : "-");
            if (SDL_getenv("GD09_SHOTLOG2")) {
                for (const auto& k : s.keyframes) {
                    std::string tg;
                    for (const auto& t : k.targets) tg += " " + t.object + "/" + t.subpart;
                    SDL_Log("  key so %.2f %.2f rot fwd %.2f %.2f %.2f dur %.0f blend %.0f fov %.2f pos %.1f %.1f %.1f parent %s/%s focal %s/%s targets%s", double(k.screenOffset[0]), double(k.screenOffset[1]), double(k.xfm.rot[3]), double(k.xfm.rot[4]), double(k.xfm.rot[5]), double(k.duration), double(k.blend), double(k.fieldOfView),
                            double(k.xfm.pos[0]), double(k.xfm.pos[1]), double(k.xfm.pos[2]), k.parent.object.c_str(), k.parent.subpart.c_str(), k.focalTarget.object.c_str(), k.focalTarget.subpart.c_str(), tg.c_str());
                }
                if (const auto* bs = dynamic_cast<const scene::BandCamShot*>(&s))
                    for (const auto& tg : bs->bandTargets)
                        SDL_Log("  band target %s anim '%s' teleport %d to %.1f %.1f %.1f rot %.2f %.2f %.2f / %.2f %.2f %.2f / %.2f %.2f %.2f", tg.target.c_str(), tg.anim.c_str(), int(tg.teleport), double(tg.to.pos[0]), double(tg.to.pos[1]), double(tg.to.pos[2]),
                                double(tg.to.rot[0]), double(tg.to.rot[1]), double(tg.to.rot[2]), double(tg.to.rot[3]), double(tg.to.rot[4]), double(tg.to.rot[5]), double(tg.to.rot[6]), double(tg.to.rot[7]), double(tg.to.rot[8]));
                std::string hl;
                for (const auto& h : s.hideList) hl += " " + h;
                SDL_Log("  near %.2f far %.0f hide%s show %zu category '%s' path '%s' ease '%s' clamp %.1f", double(s.nearPlane), double(s.farPlane), hl.c_str(), s.showList.size(),
                        s.category.c_str(), s.path.c_str(), s.easeAnim.c_str(), double(s.clampHeight));
                for (const auto& c : s.p9Crowds) {
                    const scene::Object* co = s.dir ? s.dir->resolve(c.crowd) : nullptr;
                    SDL_Log("  crowd '%s' a %u b %u entries %zu (%s)", c.crowd.c_str(), c.a, c.b, c.entries.size(), co ? co->cls.c_str() : "not found");
                }
            }
            // gd09 (spec 4.2): a BandCamShot's band targets with teleport move
            // the member to the target's transform for the shot (the
            // greenscreen stage); the others go back to their waypoints.
            // GD09_P9TELEPORT_LEGACY=1: no teleports.
            if (p9_ && band_ && !SDL_getenv("GD09_P9TELEPORT_LEGACY"))
                if (const auto* bs = dynamic_cast<const scene::BandCamShot*>(&s)) {
                    if (p9_->waypoints()) {
                        const int slot = p9_->slot();
                        for (const auto& e : p9_->waypoints()->entries)
                            if (slot >= 0 && size_t(slot) < e.slots.size()) band_->p9Place(e.object, e.slots[size_t(slot)].first, e.slots[size_t(slot)].second);
                    }
                    for (const auto& tg : bs->bandTargets)
                        if (tg.teleport) band_->p9Teleport(tg.target, tg.to);
                    // gd09 C11: a teleport target that is neither a member
                    // nor an extra (game/crowd.h) is a venue object the shot
                    // moves for itself (the crowd close-ups' crowd_left01.lit,
                    // the light on their extras): its world transform for
                    // the shot, the saved one back at the next shot [I: as
                    // the members, r6 2.3; parented objects are left].
                    // GD09_P9TELEPORTOBJ_LEGACY=1: members only.
                    static const bool objLegacy = SDL_getenv("GD09_P9TELEPORTOBJ_LEGACY") != nullptr;
                    static const World* teleWorld = nullptr;
                    static std::vector<std::pair<const scene::Object*, scene::Xfm>> teleSaved;
                    if (teleWorld != world_.get()) teleSaved.clear(), teleWorld = world_.get();
                    for (const auto& [o, x] : teleSaved) world_->pose().setLocal(o, x);
                    teleSaved.clear();
                    if (!objLegacy)
                        for (const auto& tg : bs->bandTargets) {
                            if (!tg.teleport || band_->member(tg.target)) continue;
                            bool extra = false;
                            for (const auto& x : world_->crowd().extras()) extra = extra || x->category == tg.target;
                            if (extra) continue;
                            const scene::Object* o = p9_->findInCurrent(tg.target);
                            if (!o && venue_) o = venue_->find(tg.target);
                            const scene::Trans* t = o ? gfx::transOf(o) : nullptr;
                            if (!t || !t->parent.empty()) continue;
                            teleSaved.emplace_back(o, world_->pose().local(o));
                            world_->pose().setLocal(o, tg.to);
                        }
                    band_->p9ShotStart(*bs);  // C7 (r5 2.5): override_group per target
                    // gd09 C9 (r6 1.2 step 2): each target's env_override for
                    // the shot (the shot's dir, the current dir, the venue).
                    // GD09_P9SHOTENV_LEGACY=1: none for P9 shots.
                    static const bool shotEnvLegacy = SDL_getenv("GD09_P9SHOTENV_LEGACY") != nullptr;
                    if (!shotEnvLegacy)
                        band_->p9ShotEnv(*bs, [this, bs](const std::string& n) -> const scene::Environ* {
                            if (bs->dir)
                                if (auto* e = bs->dir->resolve<scene::Environ>(n)) return e;
                            if (scene::Object* o = p9_->findInCurrent(n))
                                if (auto* e = o->as<scene::Environ>()) return e;
                            return venue_ ? venue_->find<scene::Environ>(n) : nullptr;
                        });
                }
            static const bool legacy = SDL_getenv("GD09_INTRO_LEGACY") != nullptr, noTeleport = SDL_getenv("GD09_NO_TELEPORT") != nullptr;
            if (const auto* bs = dynamic_cast<const scene::BandCamShot*>(&s); bs && band_ && !rbShots_.empty() && (!legacy || rbShotsPicking_))
                band_->rbShotStart(*bs, !noTeleport && !(backdrop_ && backdrop_->noTeleport));
        };
        director_->onShotOver = [this](const scene::CamShot& s) {
            if (p9_) p9_->shotOver(s);
            rbCamshotEnd(s);
        };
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
    // RB2's music-video venues cut on the MV VENUE track (Song::useVideoVenueTrack).
    if (song_) song_->useVideoVenueTrack(venues::isVideo(venue));
    applyEnhancedLook();  // the director's shake, the venue extras
    if (const scene::LightPreset* p = world_->firstPreset()) world_->applyPreset(*p, 0);
    if (song_ && info_) startBand(*info_, *song_);
    // The static shot's PostProc (its `postprocess` flag) [I: the director
    // selects it on every shot from phase 2 on].
    venuePostOn_ = false;
    if (const scene::CamShot* shot = venueView_->shot())
        if (auto* pp = venue_->find<scene::PostProc>(shot->flag("postprocess"))) {
            venuePost_ = gfx::postProcState(*pp, [&](const std::string& t) { return venueCache_->texture(pp, t); });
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
                // gd09 C5: the world's rev-30 bloom. The main menu's fit (every
                // pixel tinted, twice the record's gain) blows the venues out
                // to white. Default: RB2's world mask at the record's gain;
                // GD09_WORLDBLOOM30=tint keeps the menu fit, =off no bloom
                // [I: measured on hellogoodbye against the 8 xref stills,
                // whole-frame mean difference 27.7 tinted, 17.8 off, 17.7 rb2].
                static const std::string wb30 = SDL_getenv("GD09_WORLDBLOOM30") ? SDL_getenv("GD09_WORLDBLOOM30") : "";
                auto ppState = [this](const scene::PostProc& p) {
                    gfx::PostProcState st = gfx::postProcState(p, [&](const std::string& t) { return venueCache_->texture(&p, t); });
                    if (p9_ && st.bloomTint && wb30 != "tint") {
                        st.bloomTint = false;
                        st.bloomIntensity = wb30 == "off" ? 0.0f : st.bloomIntensity / st.bloomGain30;
                    }
                    return st;
                };
                // The Beatles (gd09 spec 3.7): the shot's `postprocess`
                // (cam_postproc), else song.anim's postproc keys, blended
                // from the previous key to the next. GD09_P9PP_LEGACY=1: the RB2 choice.
                static const bool p9ppLegacy = SDL_getenv("GD09_P9PP_LEGACY") != nullptr;
                if (p9_ && !p9ppLegacy) {
                    const std::string camPp = director_->shot()->flag("postprocess");
                    const scene::PostProc* cp = camPp.empty() ? nullptr : venue_->find<scene::PostProc>(camPp);
                    // r5 spec 8 (C7): a forced PostProc (win / lose) wins once
                    // its blend reaches 1, else blends over the choice below.
                    static const bool forceLegacy = SDL_getenv("GD09_P9FORCEPP_LEGACY") != nullptr;
                    const scene::PostProc* forced = forceLegacy ? nullptr : p9_->forcePostProc();
                    // gd09 C23 (r15 section 2) [C]: the world's bloom threshold is
                    // the director's sticky one: a full copy (forced at full
                    // blend, the shot's override) sets it, the key blend never
                    // does. GD09_PPTHRESH_LEGACY=1: the selected / lerped PostProc's.
                    static const bool stickyLegacy = SDL_getenv("GD09_PPTHRESH_LEGACY") != nullptr;
                    const bool sticky = !stickyLegacy && p9_->ppThreshold() >= 0;
                    gfx::PostProcState st;
                    bool any = true;
                    if (forced && p9_->forceBlend() >= 1) {
                        st = ppState(*forced);
                        if (sticky) p9_->setPpThreshold(forced->bloomThreshold);
                    } else if (cp) {
                        st = ppState(*cp);
                        if (sticky) p9_->setPpThreshold(cp->bloomThreshold);
                        if (forced) st = gfx::blendPostProc(st, ppState(*forced), p9_->forceBlend());
                    } else if (const scene::PostProc* to = p9_->ppTo()) {
                        st = ppState(*to);
                        // gd09 C22 (r14 1): postproc_interp's lerp; GD09_PPINTERPFIELDS_LEGACY=1: blendPostProc's subset.
                        static const bool interpFieldsLegacy = SDL_getenv("GD09_PPINTERPFIELDS_LEGACY") != nullptr;
                        if (const scene::PostProc* from = p9_->ppFrom(); from && from != to && p9_->ppT() < 1.0f)
                            st = interpFieldsLegacy ? gfx::blendPostProc(ppState(*from), st, p9_->ppT()) : gfx::interpPostProc(ppState(*from), st, p9_->ppT());
                        if (forced) st = gfx::blendPostProc(st, ppState(*forced), p9_->forceBlend());
                    } else if (forced) {
                        st = ppState(*forced);
                    } else {
                        any = false;
                    }
                    if (any && sticky) st.bloomThreshold = p9_->ppThreshold();
                    if (any) r.post().select(st);
                    else r.post().reset();
                    pp = nullptr;
                } else
                if (pp) {
                    gfx::PostProcState st = ppState(*pp);
                    // pp_blend_task (band_objects.dta start_shot): from the last selection.
                    if (const scene::PostProc* from = director_->postProcFrom()) st = gfx::blendPostProc(ppState(*from), st, director_->postProcBlend());
                    r.post().select(st);
                } else {
                    r.post().reset();
                }
                const CameraDirector::Dof& d = director_->dof();
                const gfx::Camera& c = director_->camera();
                // The Enhanced backdrop's own camera (D126): the shot's blur, focused on the singer.
                if (backdrop_ && backdrop_->fixedCam && d.on && d.maxBlur > 0)
                    r.post().setDof(gfx::DofState::fromShot(backdrop_->focus, d.blurDepth, d.maxBlur, backdrop_->cam.nearPlane, backdrop_->cam.farPlane));
                else if (d.on && d.maxBlur > 0) {
                    gfx::DofState ds = gfx::DofState::fromShot(d.focus, d.blurDepth, d.maxBlur, c.nearPlane, c.farPlane);
                    ds.minBlur = d.minBlur;  // gd09 C9 (r6 5.2 item 1): the keyframes' min_blur
                    r.post().setDof(ds);
                } else r.post().clearDof();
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
    rbShots_.clear();
    rbShotUsed_.clear();
    rbNextCamMs_ = -1e9f;
    rbWinShot_ = rbLoseShot_ = false;
    rbResetSongShots();
    // RB's world enter (worldbase.dta) [C data]: the mode's shots only
    // (change_proxies keeps coop_ in a band), no PS3-only ones
    // (platform_only 4), and each NORMAL shot re-keyed NORMAL<b><d><g><v>
    // by its focus flags (a far one NORMAL1111); special ones never picked.
    bool anyCoop = false;
    for (const auto& p : venue_->parts())
        for (scene::Object* o : p.milo->root().byClass("BandCamShot")) anyCoop |= o->name.rfind("coop_", 0) == 0;
    // GD09-107: the venue's disabled shots (WorldDir camshot_overrides, RB
    // 0x8228B6C8 -> 0x822883A8): each listed CamShot's +0x16c cleared (the
    // CamShot constructor RB 0x82295310 sets it to 1), and the picker
    // (0x8229E190) takes only shots with it set [C]. Harmonix's own list of
    // the shared shots that clip this venue's set; the port ignored it.
    // GD09_CAMOVERRIDES_LEGACY=1: the listed shots picked as before.
    rbVenueDisabled_.clear();
    std::set<std::string> disabledNames;
    for (const auto& p : venue_->parts()) {
        const scene::Directory& root = p.milo->root();
        auto* self = root.self ? root.self->as<scene::DirObj>() : nullptr;
        if (self && self->hasWorld)
            for (const std::string& n : self->world.camshots) disabledNames.insert(n);
    }
    for (const auto& p : venue_->parts())
        for (scene::Object* o : p.milo->root().byClass("BandCamShot"))
            if (disabledNames.count(o->name) || disabledNames.count(o->name + ".shot"))
                if (auto* c = o->as<scene::CamShot>()) rbVenueDisabled_.insert(c);
    const bool overridesLegacy = camLegacy("GD09_CAMOVERRIDES_LEGACY");
    SDL_Log("venue %s: %zu disabled shots listed, %zu found%s", venue.c_str(), disabledNames.size(), rbVenueDisabled_.size(), overridesLegacy ? " (GD09_CAMOVERRIDES_LEGACY: still picked)" : "");
    for (const auto& p : venue_->parts())
        for (scene::Object* o : p9_ ? std::vector<scene::Object*>() : p.milo->root().byClass("BandCamShot")) {
            auto* c = o->as<scene::CamShot>();
            if (!c || c->keyframes.empty()) continue;  // a shot with no keyframe frames nothing
            if (anyCoop && c->name.rfind("coop_", 0) != 0) continue;
            if (c->platformOnly == 4 || c->name.find("_ps3_") != std::string::npos) continue;
            if (!overridesLegacy && rbVenueDisabled_.count(c)) continue;
            std::string cat = c->category;
            if (cat == "NORMAL") {
                if (c->flag("special") == "TRUE" || c->flag("special") == "1") continue;
                auto on = [&](const char* k) { const std::string f = c->flag(k); return f == "TRUE" || f == "1" ? '1' : '0'; };
                cat += c->flag("distance") == "far" ? std::string("1111") : std::string{on("bass_focus"), on("drums_focus"), on("guitar_focus"), on("vocal_focus")};
            }
            rbShots_[cat].push_back(c);
        }
    // Audit 3 batch 4: the world's LOSE pick walks the venue's LOSE shots.
    if (director_ && !CameraDirector::pickLegacy())
        if (auto it = rbShots_.find("LOSE"); it != rbShots_.end()) director_->setCategoryList("LOSE", it->second);
    if (SDL_getenv("GD09_SHOTLOG")) {
        std::map<std::string, int> cats;
        for (const auto& p : venue_->parts())
            for (scene::Object* o : p.milo->root().byClass("BandCamShot"))
                if (auto* c = o->as<scene::CamShot>()) ++cats[c->category];
        std::string line;
        for (const auto& [c, n] : cats) line += " " + c + ":" + std::to_string(n);
        SDL_Log("venue shots:%s", line.c_str());
        // GD09_SHOTLOG=2: every shot's name too (forced-shot picking).
        if (SDL_getenv("GD09_SHOTLOG")[0] == '2')
            for (const auto& p : venue_->parts())
                for (scene::Object* o : p.milo->root().byClass("BandCamShot"))
                    if (auto* c = o->as<scene::CamShot>()) SDL_Log("venue shot %s %s", c->category.c_str(), o->name.c_str());
    }
    if (SDL_getenv("GD09_VENUELOG"))
        for (const auto& part : venue_->parts()) SDL_Log("venue part: %s", part.path.c_str());
    SDL_Log("venue %s %s loaded in %.0f ms: %d milos, %d proxies, shot %s", venue.c_str(), venues::variantName(variant),
            double(SDL_GetTicksNS() - start) / 1e6, int(venue_->parts().size()), int(venue_->proxies().size()),
            venueView_->shot() ? venueView_->shot()->name.c_str() : "none");
    return true;
}

void App::unloadVenue() {
    backdrop_.reset();  // it lives in the venue's world
    p9_.reset();
    p9SlotTrig_ = nullptr;
    band_.reset();
    worldDraw_ = nullptr;
    director_.reset();
    lighting_.reset();
    venueView_.reset();
    venueLabels_.reset();
    world_.reset();
    venue_.reset();
    venueCache_.reset();
    venuePath_.clear();
}

// GH2's play_sfx / synth play_sequence: the game's banks, then the venue's
// (crowd_win, encore_yes... from the UI's scripts).
void App::recordSfx(const std::string& name) {
    if (begun_ && player_ && songSfx_.size() < 8192) songSfx_.emplace_back(name, double(lastT_));
    if (sfxHistory_.size() >= 1024) sfxHistory_.erase(sfxHistory_.begin(), sfxHistory_.begin() + 512);
    sfxHistory_.push_back(name);
}

bool App::playSfxArgs(const std::string& name, float volumeDb, float pan, float transpose) {
    // Development aid: GD09_SFXLOG=1 logs every sound the scripts or the game play.
    static const bool sfxLog = envOn("GD09_SFXLOG");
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
// menus the song's quickplay one). GD09_CHAR=<outfit>, GD09_GUITAR=<guitar>
// and GD09_SKIN=<skin> override player 0's; GD09_NO_BAND=1 leaves the
// stage empty.
void App::startBand(const SongInfo& info, const Song& song, bool backdrop) {
    band_.reset();
    if (!world_ || envOn("GD09_NO_BAND")) return;
    Band::Config cfg;
    cfg.players = backdrop ? 1 : twoPlayers(mode_) ? 2 : 1;
    // gd09 (spec 2.2 steps 5-7): the Beatles' members, their outfit set
    // (venue_outfit / the song pref's dreamscape_outfit), era and tempo.
    if (p9_) {
        const std::string v = venue_ ? venue_->name() : std::string();
        cfg.p9 = true;
        cfg.p9Era = v == "budokan" || v == "cavern" || v == "shea" || v == "sullivan" ? "early" : "dream";
        cfg.p9Tempo = p9Pref_.tempo;
        cfg.p9Outfit = v == "budokan" ? "budokan01" : v == "dreamscape" ? p9Pref_.dreamscapeOutfit : v;
        if (const char* o = SDL_getenv("GD09_P9OUTFIT")) cfg.p9Outfit = o;
        // gd09 C7 (r5 2.4, 4.1): the song / venue clip milos, the lip syncs' milo, the instruments.
        cfg.p9SongClips = p9Pref_.songClips;
        cfg.p9Venue = v == "dreamscape" ? std::string("dreamscape") : v;
        cfg.p9SongMilo = p9::songMiloPath(*data_, p9SongId_);
        cfg.p9Dreamscape = v == "dreamscape";
        cfg.p9DreamOutfit = p9Pref_.dreamscapeOutfit;
        cfg.p9HistOutfit = v == "dreamscape" ? p9Pref_.studioOutfit : cfg.p9Outfit;
        // gd09 C9 (r6 6.2 item 1): a dreamscape song starts in the outfit the
        // dream_outfit rule gives for the director's first dir: abbeyroad
        // (and the empty symbol) the studio outfit, a dream scene the
        // dreamscape one. GD09_P9OUTFITINIT_LEGACY=1: dreamscape_outfit.
        if (v == "dreamscape" && !SDL_getenv("GD09_P9OUTFIT") && !SDL_getenv("GD09_P9OUTFITINIT_LEGACY") && !p9Pref_.studioOutfit.empty())
            cfg.p9Outfit = p9_->abbey() ? p9Pref_.studioOutfit : p9Pref_.dreamscapeOutfit;
        for (size_t i = 0; i < 4; ++i) cfg.p9Instruments[i] = p9Pref_.instruments[i];
        SDL_Log("p9: band song clips %s venue %s instruments %s / %s / %s / %s", cfg.p9SongClips.c_str(), cfg.p9Venue.c_str(),
                p9Pref_.instruments[0].empty() ? "-" : p9Pref_.instruments[0][0].c_str(), p9Pref_.instruments[1].empty() ? "-" : p9Pref_.instruments[1][0].c_str(),
                p9Pref_.instruments[2].empty() ? "-" : p9Pref_.instruments[2][0].c_str(), p9Pref_.instruments[3].empty() ? "-" : p9Pref_.instruments[3][0].c_str());
    }
    // Co-op: a player on the bass plays the bass track (bass_strum) [C data: char_objects.dta].
    if (!backdrop && mode_ == DevMode::Coop)
        for (int p = 0; p < 2; ++p) cfg.bass[size_t(p)] = parts_[size_t(p)] == "bass";
    if (!backdrop) {
        cfg.character = bandOutfit_, cfg.guitar = bandGuitar_, cfg.skin = bandSkin_;
        cfg.encore = encoreCheck_, cfg.campaignFinal = campaignFinal_;
        if (const char* c = SDL_getenv("GD09_CHAR")) cfg.character[0] = c;
        // C30 (GAP-023): the instruments the players play (their members are
        // selectable premades without a character of their own).
        for (int p = 0; p < 4; ++p) {
            const std::string part = p == 0 ? parts_[0] : (size_t(p - 1) < rbBandSetup_.size() ? rbBandSetup_[size_t(p - 1)].part : std::string());
            if (!part.empty()) cfg.rbPlayerParts.push_back(part == "drums" ? "drum" : part);
        }
        // Rock Band: the players' own characters (the creator's) on stage in
        // their instrument's slot [I: RB's slot choice].
        if (ui_) {
            Interp& in = ui_->interp();
            for (int p = 0; p < 4; ++p) {
                const std::string part = p == 0 ? parts_[0] : (size_t(p - 1) < rbBandSetup_.size() ? rbBandSetup_[size_t(p - 1)].part : std::string());
                if (part.empty()) continue;
                const Value pc = in.send("game", "get_player_config", {Value::integer(p)});
                const Value ch = pc.object ? in.send(pc.object, "get_char", {}) : Value::integer(0);
                SDL_Log("band: player %d (%s) character %s (%s)", p, part.c_str(), ch.object ? ch.object->name().c_str() : ch.str().c_str(),
                        ch.object ? ch.object->className().c_str() : "none");
                // C61: a player on the lobby's premade row (prefab_<inst>)
                // plays the premade the lobby showed (Band::rbLobbyPrefab),
                // not another per-song pick. GD09_LOBBY_PREFAB_LEGACY=1: the per-song pick.
                if (ch.object && ch.object->name().rfind("prefab_", 0) == 0 && !envOn("GD09_LOBBY_PREFAB_LEGACY")) {
                    const std::string pre = Band::rbLobbyPrefab(*data_, ch.object->name().substr(7), p);
                    if (!pre.empty()) cfg.rbPrefab[part == "drums" ? "drum" : part] = pre;
                    continue;
                }
                if (!ch.object || ch.object->className() != "TourCharLocal") continue;
                Band::Config::RbLook look;
                look.gender = in.send(ch.object, "get_gender", {}).str();
                look.skin = in.send(ch.object, "skin_color", {}).integerValue();
                look.attitude = uint32_t(in.send(ch.object, "get_attitude", {}).integerValue());
                look.weight = in.send(ch.object, "get", {Value::symbol("weight")}).number();
                look.height = in.send(ch.object, "get", {Value::symbol("height")}).number();
                const Value ol = in.send(ch.object, "outfit_list", {});
                if (ol.array)
                    for (const Value& e : *ol.array)
                        if (e.array && e.array->size() >= 2) look.outfit[(*e.array)[0].str()] = (*e.array)[1].str();
                look.patches = ui::rbWornPatches(*ui_, ch.object);
                if (!look.outfit.empty()) cfg.rbLooks[part == "drums" ? "drum" : part] = look;
            }
        }
        if (const char* g = SDL_getenv("GD09_GUITAR")) cfg.guitar[0] = g, cfg.skin[0].clear();
        if (const char* k = SDL_getenv("GD09_SKIN")) cfg.skin[0] = k;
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
        // The band's performance MIDI drives the on-stage band's animation. A
        // foreign song's MIDI lives on its own disc (data_ can't read it, and
        // info.audio.midiPath is empty), so take its bytes from the shared
        // reader. GH1 / GH2 / Rocks the 80s share Rock Band's band/venue track
        // layout, so the band animates for a foreign song as for a native one.
        // (Reading the empty native path used to throw "File not in archive" and
        // reset the band, leaving a foreign song with NO BAND on stage.)
        Bytes perfMidi = info.foreign() ? loadForeignMidi(foreignLib_, info) : data_->read(info.audio.midiPath);
        // A GH3 foreign song ships no performance MIDI (its band/venue data is
        // compiled QB, not a MIDI, so the reader returns no bytes). Borrow a
        // native Rock Band song's performance MIDI so the band is still ON STAGE
        // and animating generically — exact fretting to the foreign chart stays
        // the known deferred limitation, but an absent band is a bug. Round-robin
        // a native song for variety.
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
        // parseMidi throws on empty/invalid bytes; keep the band present even
        // with no usable MIDI by handing loadSong an empty tempo-only MidiFile.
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

// A Rock Band shot of `category`, at random among the venue's, not the
// one playing when there is another [I: RB's BandDirector picks by the
// band members in view and the shot's flags, not read yet].
const scene::CamShot* App::rbShot(const std::string& category, const std::function<bool(const scene::CamShot&)>& ok) {
    auto it = rbShots_.find(category);
    if (it == rbShots_.end() || it->second.empty()) return nullptr;
    // RB's picker (0x8229F0D0) [C]: the unused shots that pass the filter
    // first (all of them reset when none is left), weighted by
    // selection_weight; the current shot is not restarted.
    std::vector<const scene::CamShot*> pool;
    for (int pass = 0; pass < 2 && pool.empty(); ++pass) {
        if (pass == 1)
            for (const scene::CamShot* c : it->second) rbShotUsed_.erase(c);
        for (const scene::CamShot* c : it->second)
            if ((!ok || ok(*c)) && !rbShotUsed_.count(c)) pool.push_back(c);
    }
    if (pool.empty()) return nullptr;
    float total = 0;
    for (const scene::CamShot* c : pool) total += std::max(0.0f, c->selectionWeight);
    rbShotSeed_ = rbShotSeed_ * 1664525u + 1013904223u;
    float r = float((rbShotSeed_ >> 8) & 0xFFFF) / 65536.0f * total;
    const scene::CamShot* pick = pool.back();
    for (const scene::CamShot* c : pool)
        if ((r -= std::max(0.0f, c->selectionWeight)) < 0) {
            pick = c;
            break;
        }
    rbShotUsed_.insert(pick);
    return pick;
}

// The song's first shot (worldbase.dta's WORLD_OBJECT_BASE game_start)
// [C data]: the mode's intro_category (modes.dta: qp_solo, tour_solo,
// practice INTRO_VENUE; the band's coop_intro_category; defaults INTRO);
// INTRO_VENUE / INTRO_QUICK: find_shot of that category; INTRO:
// construct_active_shot, a shot of INTRO with each active player's focus
// (bass_focus, drums_focus, guitar_focus, vocal_focus), the first played
// first [I: the chain's next shots (next_shot) are not followed]. GD09-098:
// the port drew any INTRO shot, a close-up of a random member.
// GD09_INTRO_LEGACY=1: as before.
// A venue label's text when the venue's scripts have not set it: what
// worldbase.dta's game enter sets for each active player [C data] (the port
// runs that enter without the game's players): name_<part>.lbl and its
// shadow the character's name (the premade's locale prefab_<name>),
// gamertag_<part>.lbl and its shadow the player's name ("Player 1", no
// profile, as the reference), on_<part>.lbl the track icon; any other the
// label's own text (on_<part>01.lbl: the icon) or its localized token.
std::string App::rbVenueLabelText(const scene::BandLabel& l) const {
    const std::string& n = l.name;
    auto part = [&](const std::string& prefix) -> std::string {
        if (n.rfind(prefix, 0) != 0) return {};
        std::string p = n.substr(prefix.size());
        for (const char* suffix : {"_shadow.lbl", ".lbl"})
            if (p.size() > std::strlen(suffix) && p.compare(p.size() - std::strlen(suffix), std::strlen(suffix), suffix) == 0) return p.substr(0, p.size() - std::strlen(suffix));
        return {};
    };
    auto seatOf = [&](const std::string& p) {
        const std::string want = p == "drums" ? "drum" : p;
        for (size_t i = 0; i < seats_.size(); ++i)
            if (seats_[i].part == want || (want == "drum" && seats_[i].part == "drums")) return int(i);
        return seats_.empty() && parts_[0] == want ? 0 : -1;
    };
    if (const std::string p = part("name_"); !p.empty()) {
        // C37 (GAP-053): the part's player's character name, as worldbase.dta
        // enter sets it ({get_character_name $player}: PlayerConfig char_name,
        // the tour rocker's "Ady" in the original's gig intro, not the band
        // member's prefab id "guitar16"); a player without a character of
        // their own (quick play's stand-ins) keeps the prefab's name.
        if (ui_) {
            const int seat = seatOf(p);
            const int pn = seat >= 0 ? seat : seats_.empty() && parts_[0] == (p == "drums" ? std::string("drum") : p) ? 0 : -1;
            if (pn >= 0) {
                Interp& in = ui_->interp();
                const Value cfg = in.send("gamecfg", "get_player_config", {Value::integer(pn)}, false);
                if (cfg.object)
                    if (const std::string n = in.send(cfg.object, "char_name", {}, false).str(); !n.empty() && n != "0") {
                        // A3-019: quick play's stand-in characters (ui/rb_natives
                        // prefab_<part>: "Guitarist" / "Drummer" / "Singer") are
                        // not characters: the card names the band member's
                        // premade ("Penelope McQueen" in the original's quick
                        // play) [M fa/orig/nA_fail]. GD09_INTRONAME_LEGACY=1: the stand-in's.
                        static const bool nameLegacy = SDL_getenv("GD09_INTRONAME_LEGACY") != nullptr;
                        if (nameLegacy || (n != "Guitarist" && n != "Drummer" && n != "Singer")) return n;
                    }
            }
        }
        const std::string slot = "player_" + std::string(p == "drums" ? "drum" : p) + "0";
        Band::Member* m = band_ ? band_->member(slot) : nullptr;
        const std::string prefab = m ? ::rbMemberPrefab(m) : std::string();
        if (prefab.empty()) return {};
        const std::string loc = ui_ ? ui_->localize("prefab_" + prefab) : labelLocale_ ? labelLocale_->text("prefab_" + prefab) : std::string();
        return loc.empty() || loc == "prefab_" + prefab ? prefab : loc;
    }
    if (const std::string p = part("gamertag_"); !p.empty()) {
        const int seat = seatOf(p);
        return seat < 0 ? std::string() : "Player " + std::to_string(seat + 1);
    }
    if (l.localize) return ui_ ? ui_->localize(l.textToken) : labelLocale_ ? labelLocale_->text(l.textToken) : l.textToken;
    return l.text;
}

std::vector<const scene::CamShot*> App::rbIntroShots() {
    std::string cat = !rbIntroCatAtLoad_.empty() ? rbIntroCatAtLoad_ : ui_ ? gameCfgValue(*ui_, "intro_category").str() : std::string();
    if (cat.empty() || cat == "0") cat = "INTRO";
    // C32 (GAP-024/025): worldbase.dta get_intro_category, {in_video_venue}
    // INTRO_VENUE before the mode's [C data]: the music-video venues' one
    // INTRO_VENUE shot (coop_intro-venue.shot, 157 frames, intro.pp, its
    // triggers game_start.trig / song_start.trig) runs the film-leader
    // countdown from song -5.27 s. Without it (`--song`, no menus: INTRO,
    // none in those venues) the clock started at -2 s and the countdown ran
    // 3 s late, over the track.
    if (venue_ && venues::isVideo(venue_->name()) && rbShots_.count("INTRO_VENUE")) cat = "INTRO_VENUE";
    if (SDL_getenv("GD09_SHOTLOG")) SDL_Log("intro category %s (mode %s)", cat.c_str(), ui_ ? ui_->session().mode.c_str() : "-");
    if (SDL_getenv("GD09_SHOTLOG"))
        if (auto it = rbShots_.find(cat); it != rbShots_.end())
            for (const scene::CamShot* c : it->second)
                SDL_Log("intro pool %s: %.0f frames, next_shot '%s', weight %.2f, focus g%s b%s d%s v%s", c->name.c_str(), double(c->lengthFrames()), c->flag("next_shot").c_str(),
                        double(c->selectionWeight), c->flag("guitar_focus").c_str(), c->flag("bass_focus").c_str(), c->flag("drums_focus").c_str(), c->flag("vocal_focus").c_str());
    auto nextOf = [&](const scene::CamShot* c) -> const scene::CamShot* {
        auto* b = dynamic_cast<const scene::BandCamShot*>(c);
        if (!b || b->nextShot.empty() || !venue_) return nullptr;
        return venue_->find<scene::CamShot>(b->nextShot);
    };
    std::vector<const scene::CamShot*> chain;
    if (cat == "INTRO") {
        // construct_active_shot: per active player find_shot_segment, the
        // shot and its own next_shot (one step), then the chain relinked.
        auto focus = [](const std::string& part) {
            return part == "bass" ? "bass_focus" : part == "drum" ? "drums_focus" : part == "vocals" ? "vocal_focus" : "guitar_focus";
        };
        std::vector<std::string> parts;
        for (const RbSeat& seat : seats_) parts.push_back(seat.part);
        if (parts.empty()) parts.push_back(parts_[0]);
        for (const std::string& part : parts) {
            const std::string f = focus(part);
            const scene::CamShot* s = rbShot("INTRO", [&](const scene::CamShot& c) { return c.flag(f) == "TRUE" || c.flag(f) == "1"; });
            // Development aid: GD09_INTRO_SHOT=<shot> (coop_intro_match_drums_m05.shot) in place of the random pick.
            if (const char* e = SDL_getenv("GD09_INTRO_SHOT"); e && *e && venue_)
                if (const scene::CamShot* forced = venue_->find<scene::CamShot>(e)) s = forced;
            if (!s) continue;
            chain.push_back(s);
            if (const scene::CamShot* n = nextOf(s)) chain.push_back(n);
        }
    } else if (const scene::CamShot* s = rbShot(cat)) {
        // find_shot: the shot keeps its own next_shot chain.
        for (const scene::CamShot* c = s; c && chain.size() < 16; c = nextOf(c)) chain.push_back(c);
    }
    if (chain.empty())
        if (const scene::CamShot* s = rbShot("INTRO")) chain.push_back(s);
    if (SDL_getenv("GD09_SHOTLOG"))
        for (const scene::CamShot* shot : chain)
            SDL_Log("intro shot %s: %.0f frames, next_shot '%s', postprocess '%s' lighting_override '%s'", shot->name.c_str(), double(shot->lengthFrames()),
                    shot->flag("next_shot").c_str(), shot->flag("postprocess").c_str(), shot->flag("lighting_override").c_str());
    if (SDL_getenv("GD09_SHOTLOG"))
        for (const scene::CamShot* shot : chain)
            SDL_Log("intro shot %s: lighting_preset '%s' lighting_category '%s'", shot->name.c_str(), shot->flag("lighting_preset").c_str(), shot->flag("lighting_category").c_str());
    if (SDL_getenv("GD09_SHOTLOG"))
        for (const scene::CamShot* shot : chain)
            if (auto* b = dynamic_cast<const scene::BandCamShot*>(shot))
                for (const auto& tg : b->bandTargets)
                    SDL_Log("intro shot %s: target %s anim '%s' freeze %d delay %.2f teleport %d return %d", shot->name.c_str(), tg.target.c_str(), tg.anim.c_str(),
                            int(tg.freeze), double(tg.freezeDelay), int(tg.teleport), int(tg.returns));
    return chain;
}

// The song's camera state back to RB's game start (worldbase.dta enter /
// game_start): the intro sets $camera.directed_cut TRUE before it forces
// the intro shot [C data]; one_time_played and the directed cuts are the
// song's.
void App::rbResetSongShots() {
    if (director_) director_->clearEndPicks();
    rbVenueNote_ = rbVenueEvent_ = 0;
    rbDirected_ = true;
    rbPendingPick_ = false;
    rbOneTimePlayed_.clear();
    rbDirectedCuts_.clear();
    rbDirectedNext_ = 0;
    rbDirectedBuilt_ = false;
    rbCamCues_.clear();
    rbFailedNow_ = 0;
}

// A shot the VENUE track's rules start (force_shot): its targets through
// onShotStarted; start_shot sets one_time_played [C data].
void App::rbStartShot(const scene::CamShot* next, float t) {
    if (!next || !director_) return;
    static const bool log = SDL_getenv("GD09_SHOTLOG") != nullptr;
    if (log) SDL_Log("shot %.0f: %s (%s, %s %s)", double(t), next->name.c_str(), next->category.c_str(), next->flag("distance").c_str(), next->flag("facing").c_str());
    if (const auto* bs = dynamic_cast<const scene::BandCamShot*>(next); bs && log)
        for (const auto& tg : bs->bandTargets) SDL_Log("  target %s anim %s teleport %d", tg.target.c_str(), tg.anim.c_str(), int(tg.teleport));
    rbOneTimePlayed_.insert(next);
    rbShotsPicking_ = true;
    director_->forceShot(next);  // its targets: onShotStarted
    rbShotsPicking_ = false;
}

// A directed cut's shot (midi_parsers.dta world_focus_parser get_shot)
// [C data]: find_shot of the category with (valid_male 1) / (valid_female
// 1) by the gender of the member the category names (bass, drum, guitar,
// vocal: player_<inst>0) and (valid_banger / dramatic / rocker / spazz 1)
// by its attitude; nothing acceptable: no cut. The shots' valid_* default
// TRUE (band_objects.dta BandCamShot). GD09_DIRFILTER_LEGACY=1: any shot.
const scene::CamShot* App::rbDirectedShot(const std::string& cat) {
    if (camLegacy("GD09_DIRFILTER_LEGACY")) return rbShot(cat);
    const Band::Member* who = nullptr;
    const char* inst = cat.find("bass") != std::string::npos    ? "bass"
                       : cat.find("drum") != std::string::npos  ? "drum"
                       : cat.find("guitar") != std::string::npos ? "guitar"
                       : cat.find("vocal") != std::string::npos ? "vocals"
                                                                : nullptr;
    if (inst && band_)
        for (const auto& m : band_->members())
            if (m->slot == std::string("player_") + inst + "0") who = m.get();
    if (!who) return rbShot(cat);
    std::string genre;
    if (who->rbFlags & 256u) genre = "valid_rocker";
    else if (who->rbFlags & 512u) genre = "valid_dramatic";
    else if (who->rbFlags & 1024u) genre = "valid_banger";
    else if (who->rbFlags & 2048u) genre = "valid_spazz";
    const std::string gender = who->rbGender == "male" ? "valid_male" : who->rbGender == "female" ? "valid_female" : "";
    auto valid = [](const scene::CamShot& c, const std::string& k) {
        if (k.empty()) return true;
        const std::string v = c.flag(k);
        return v.empty() || (v != "0" && v != "FALSE");
    };
    return rbShot(cat, [&](const scene::CamShot& c) { return valid(c, gender) && valid(c, genre); });
}

// worldbase.dta pick_new_shot, the band's branch [C data]: the category
// NORMAL<b d g v> from the held focus notes (none: a random one of 8), the
// filter on facing / distance / one_time_played; $camera.directed_cut
// cleared. Nothing acceptable: no cut (RB 0x8229F0D0 returns 0) [C].
const scene::CamShot* App::rbPickNormal(float t) {
    auto held = [&](int pitch) {
        for (const VenueNote& n : song_->venueNotes)
            if (n.track == VenueNote::Track::Venue && n.pitch == pitch && n.ms <= t + 1 && (n.endMs < 0 ? n.ms + 1 >= t : n.endMs > t)) return true;
        return false;
    };
    rbDirected_ = false;
    const scene::CamShot* cur = director_->shot();
    const std::string facing = cur ? cur->flag("facing") : std::string();
    const std::string dist = cur ? cur->flag("distance") : std::string();
    bool focus[4] = {held(61), held(62), held(63), held(64)};  // bass, drums, guitar, vocal
    if (focus[1] && focus[0] + focus[2] + focus[3] >= 2) focus[1] = false;
    const int numFocus = focus[0] + focus[1] + focus[2] + focus[3];
    // A solo mode (gamemode is_solo: max_players 1) with two members in
    // focus: the player's own instrument in their place (it replaces the
    // bass, else the guitar, else one of the other two at random) [C data].
    // GD09_SOLOFOCUS_LEGACY=1: the notes as they are.
    if (numFocus == 2 && !camLegacy("GD09_SOLOFOCUS_LEGACY")) {
        const bool solo = ui_ ? gameCfgValue(*ui_, "max_players").integerValue() == 1 : (!twoPlayers(mode_) && seats_.empty());
        if (solo) {
            const std::string& p = parts_[0];
            const int me = p.rfind("bass", 0) == 0 ? 0 : p.rfind("drum", 0) == 0 ? 1 : p.rfind("vocal", 0) == 0 ? 3 : 2;
            if (!focus[me]) {
                focus[me] = true;
                // the one it replaces: bass first (guitar for a bassist), else a random other
                const int first = me == 0 ? 2 : 0;
                if (focus[first]) {
                    focus[first] = false;
                } else {
                    int others[2], n = 0;
                    for (int k = 3; k >= 0 && n < 2; --k)
                        if (k != me && k != first) others[n++] = k;
                    rbShotSeed_ = rbShotSeed_ * 1664525u + 1013904223u;
                    focus[others[(rbShotSeed_ >> 8) & 1]] = false;
                }
            }
        }
    }
    const bool any = focus[0] || focus[1] || focus[2] || focus[3];
    const bool forceFar = held(71), forceClose = held(72), noClose = held(73) || (forceClose && numFocus > 1);
    const bool noBehind = held(70) || dist == "behind";
    bool farOk = dist != "far" && !any;
    std::string cat;
    if (forceFar) cat = "NORMAL1111";
    else if (any) cat = std::string("NORMAL") + (focus[0] ? '1' : '0') + (focus[1] ? '1' : '0') + (focus[2] ? '1' : '0') + (focus[3] ? '1' : '0');
    else {
        static const char* kCats[] = {"0001", "0010", "0100", "1000", "1111", "1100", "0110", "0011"};
        rbShotSeed_ = rbShotSeed_ * 1664525u + 1013904223u;
        cat = std::string("NORMAL") + kCats[(rbShotSeed_ >> 8) % 8];
    }
    // one_time shots once a song: the milos keep the flag as 1, not TRUE
    // (start_shot sets one_time_played) [C data]. GD09_ONETIME_LEGACY=1: TRUE only.
    const bool oneTimeLegacy = camLegacy("GD09_ONETIME_LEGACY");
    auto filter = [&](const scene::CamShot& c) {
        const std::string f = c.flag("facing"), d = c.flag("distance");
        if (oneTimeLegacy) {
            if (c.flag("one_time") == "TRUE" && rbShotUsed_.count(&c)) return false;
        } else if (const std::string o = c.flag("one_time"); (o == "TRUE" || o == "1") && rbOneTimePlayed_.count(&c)) {
            return false;
        }
        if (dist != "behind" && !facing.empty() && facing != "null" && f == facing) return false;  // alternate left / right
        if (forceFar) return d == "far";
        if (forceClose && !noClose) return d == "closeup";
        if (d == "far" && !farOk) return false;
        if (d == "behind" && noBehind) return false;
        if (d == "closeup" && noClose) return false;
        return true;
    };
    const scene::CamShot* s = rbShot(cat, filter);
    // GD09_PICKFAIL_LEGACY=1: the port's fallbacks (the category unfiltered,
    // then NORMAL1111), which always cut.
    if (camLegacy("GD09_PICKFAIL_LEGACY")) {
        if (!s) s = rbShot(cat);
        if (!s) s = rbShot("NORMAL1111", filter);
    } else if (!s && SDL_getenv("GD09_SHOTLOG")) {
        SDL_Log("shot %.0f: No acceptable camera shot: cats(%s), the shot stays", double(t), cat.c_str());
        if (auto it = rbShots_.find(cat); it != rbShots_.end())
            for (const scene::CamShot* c : it->second) {
                std::string props;
                const auto& pc = c->header.props.children;
                for (size_t i = 0; i + 1 < pc.size(); i += 2) props += " " + pc[i].str + "=" + std::to_string(pc[i + 1].raw);
                SDL_Log("  props:%s flags 0x%x", props.c_str(), c->bcsFlags);
                SDL_Log("  %s facing %s (cur %s) distance %s (cur %s) one_time %s played %d", c->name.c_str(), c->flag("facing").c_str(), facing.c_str(),
                        c->flag("distance").c_str(), dist.c_str(), c->flag("one_time").c_str(), int(rbOneTimePlayed_.count(c)));
            }
        else
            SDL_Log("  no shots of %s", cat.c_str());
    }
    return s;
}

// A BandCamShot's end (band_objects.dta shot_over) [C data]: its next_shot
// forced, else the world's camshot_end: next_cam_beat -10000, then after a
// directed shot (the intro, a directed cut) pick_new_shot at once, else
// next_cam_beat 2 beats on (the last frame holds and the VENUE track's cuts
// within 2 beats are skipped). The port held a directed shot's last frame
// until the next note 60. GD09_SHOTEND_LEGACY=1: as before.
void App::rbCamshotEnd(const scene::CamShot& shot) {
    if (!song_ || !begun_ || rbShots_.empty() || !director_ || director_->shot() != &shot || camLegacy("GD09_SHOTEND_LEGACY")) return;
    if (rbWinShot_ || rbLoseShot_) return;  // the port's WIN / LOSE shot stays (game_win_camera not ported)
    const float t = rbShotsT_;
    const bool introEnd = !rbIntroChain_.empty() && rbIntroChain_.back() == &shot;
    if (const auto* b = dynamic_cast<const scene::BandCamShot*>(&shot); b && !b->nextShot.empty() && !introEnd && venue_)
        if (const scene::CamShot* n = venue_->find<scene::CamShot>(b->nextShot)) {
            rbStartShot(n, t);
            rbCutInUpdate_ = true;
            return;
        }
    rbNextCamMs_ = -1e9f;
    if (rbDirected_) {
        // The intro's chain ends as the clock reaches 0 (its duration_seconds
        // add 0.0425 s a shot); the port's shots end that much earlier: the
        // pick waits for 0.
        if (t < 0) {
            rbPendingPick_ = true;
            return;
        }
        if (const scene::CamShot* s = rbPickNormal(t)) rbStartShot(s, t), rbCutInUpdate_ = true;
    } else {
        const double div = std::max(1, song_->tempo.division());
        rbNextCamMs_ = float(song_->tempo.tickToMs(song_->tempo.msToTick(std::max(0.0f, t)) + 2 * div));
    }
}

// The VENUE track's camera (worldbase.dta pick_new_shot, midi_parsers.dta's
// world_camera_parser / world_focus_parser) [C data]: note 60 picks a
// NORMAL<bass drums guitar vocal> shot from the held focus notes 61..64 and
// the held 70..73 (no_behind, force_far, force_closeup, no_closeup), facing
// alternating and no far after far; [do_directed_cut <cat>] forces that
// category's shot from its zero_time before the event and holds note-60
// picks until the event + its min_time; LOSE when the band fails, WIN after
// the song. [I: the 1/8-beat lead.]
void App::rbShots(float t) {
    if (rbShots_.empty() || !director_ || !song_) return;
    rbShotsT_ = t;
    const scene::CamShot* next = nullptr;
    // Audit 3 batch 4 (rules3 2.3 / 4.3): game_over (worldbase.dta) detaches
    // the world's MIDI parsers: from [end] (or the fail) on, no venue-track
    // cut, directed cut or fail / revive pick; the camera follows the win /
    // lose chain alone. Before, NORMAL cuts kept coming during the win chain.
    // GD09_ENDCUTS_LEGACY=1: as before.
    static const bool endCutsLegacy = envOn("GD09_ENDCUTS_LEGACY");
    const bool detached = !endCutsLegacy && (rbWinShot_ || rbLoseShot_ || songLost() || t >= song_->endMs);
    if (detached) {
        rbVenueNote_ = song_->venueNotes.size();
        rbCamCues_.clear();
        rbDirectedNext_ = rbDirectedCuts_.size();
        rbPendingPick_ = false;
    }
    if (rbPendingPick_ && t >= 0) {
        rbPendingPick_ = false;
        if (director_->shot() && std::find(rbIntroChain_.begin(), rbIntroChain_.end(), director_->shot()) != rbIntroChain_.end() && !rbLoseShot_)
            next = rbPickNormal(t);
    }
    while (rbVenueNote_ < song_->venueNotes.size() && song_->venueNotes[rbVenueNote_].ms <= t) {
        const VenueNote& n = song_->venueNotes[rbVenueNote_++];
        if (n.track == VenueNote::Track::Venue && n.pitch == 60 && t >= rbNextCamMs_ && !rbLoseShot_)
            if (const scene::CamShot* s = rbPickNormal(t)) next = s;
    }
    // midi_parsers.dta's text: the directed cut's shot chosen as the VENUE
    // track is read (get_shot), its start moved zero_time (frames, 30 a
    // second) before the event; start_directed_cut then holds the picks
    // for (min_time + zero_time) / 30 s, to the event + min_time [C data].
    // The port never cut: it looked for "[do_directed_cut ", but the song's
    // texts are kept without their brackets (chart.cpp eventText); it also
    // started the shot at the event and read zero_time from the header's
    // properties (none: 0). GD09_DIRECTED_LEGACY=1: as before (no cuts).
    // worldbase.dta player_failed / player_saved_activate [C data]: the
    // shot picked at once, picks held for (min_time + zero_time) / 30 s.
    while (!rbCamCues_.empty() && rbCamCues_.front().ms <= t) {
        const RbCamCue cue = rbCamCues_.front();
        rbCamCues_.erase(rbCamCues_.begin());
        rbFailedNow_ = std::max(0, rbFailedNow_ + (cue.revive ? -1 : 1));
        if (rbLoseShot_) continue;
        const scene::CamShot* s = rbShot(cue.cat);
        if (SDL_getenv("GD09_SHOTLOG")) SDL_Log("band %s shot %s at %.0f ms (members out %d)", cue.revive ? "revive" : "fail", s ? s->name.c_str() : "(none)", double(t), rbFailedNow_);
        if (!s) continue;
        next = s;
        rbDirected_ = true;
        const auto* b = dynamic_cast<const scene::BandCamShot*>(s);
        const float mt = (std::atof(s->flag("min_time").c_str()) + (b ? b->zeroTime : 0.0f)) / 30.0f;
        rbNextCamMs_ = t + mt * 1000.0f;
    }
    const std::string key = "[do_directed_cut ";
    auto directedCat = [&](const std::string& e, size_t from) {
        std::string cat = e.substr(from);
        while (!cat.empty() && (cat.back() == ']' || cat.back() == ' ')) cat.pop_back();
        return cat;
    };
    if (!camLegacy("GD09_DIRECTED_LEGACY")) {
        if (!rbDirectedBuilt_ && (band_ || t >= 0)) {
            rbDirectedBuilt_ = true;
            for (const SongEvent& ev : song_->venueEvents)
                if (ev.text.rfind("do_directed_cut ", 0) == 0 || ev.text.rfind(key, 0) == 0)
                    if (const scene::CamShot* s = rbDirectedShot(directedCat(ev.text, ev.text.find(' ') + 1))) {
                        const auto* b = dynamic_cast<const scene::BandCamShot*>(s);
                        const float zt = b ? b->zeroTime : 0.0f;
                        rbDirectedCuts_.push_back({ev.ms - zt / 30.0f * 1000.0f, ev.ms, s});
                    }
            std::stable_sort(rbDirectedCuts_.begin(), rbDirectedCuts_.end(), [](const RbDirectedCut& a, const RbDirectedCut& b) { return a.startMs < b.startMs; });
        }
        while (rbDirectedBuilt_ && rbDirectedNext_ < rbDirectedCuts_.size() && rbDirectedCuts_[rbDirectedNext_].startMs <= t) {
            const RbDirectedCut& c = rbDirectedCuts_[rbDirectedNext_++];
            if (rbLoseShot_) continue;
            if (rbFailedNow_ > 0 && !envOn("GD09_FAILSHOTS_LEGACY")) continue;  // start_directed_cut: num_players_failed 0 only
            next = c.shot;
            rbDirected_ = true;
            rbNextCamMs_ = c.eventMs + std::atof(c.shot->flag("min_time").c_str()) / 30.0f * 1000.0f;
        }
    } else {
        while (rbVenueEvent_ < song_->venueEvents.size() && song_->venueEvents[rbVenueEvent_].ms <= t) {
            const std::string& e = song_->venueEvents[rbVenueEvent_++].text;
            if (e.compare(0, key.size(), key) == 0 && !rbLoseShot_) {
                if (const scene::CamShot* s = rbShot(directedCat(e, key.size()))) {
                    next = s;
                    rbDirected_ = true;
                    const float minT = std::atof(s->flag("min_time").c_str()), zero = std::atof(s->flag("zero_time").c_str());
                    rbNextCamMs_ = t + (minT + zero) / 30.0f * 1000.0f;
                }
            }
        }
    }
    static const bool endLegacy = SDL_getenv("GD09_WINCHAIN_LEGACY") != nullptr;
    if (songLost() && !rbLoseShot_) {
        rbLoseShot_ = true;  // game_lost: LOSE at the moment the band fails [C data]
        if (!endLegacy) rbBuildEndChain(false, t);
        else if (const scene::CamShot* s = rbShot("LOSE")) next = s;
    }
    if (t >= song_->endMs && !rbWinShot_ && !rbLoseShot_) {
        rbWinShot_ = true;
        if (!endLegacy) rbBuildEndChain(true, t);
        else if (const scene::CamShot* s = rbShot("WIN")) next = s;
    }
    if (!endLegacy && (rbWinShot_ || rbLoseShot_)) rbStepEndChain();
    if (t < 0) {
        rbWinShot_ = rbLoseShot_ = false;
        if (rbDirectedNext_ == 0 || camLegacy("GD09_DIRECTED_LEGACY")) rbNextCamMs_ = -1e9f;
    }
    if (next && next != director_->shot()) rbStartShot(next, t);
}

// Audit 3 B2 (worldbase.dta game_won -> game_win_camera, the mode's
// win_camera): one WIN_PRE shot (when the venue has one), then one WIN shot
// per active player with that player's focus (guitar_focus / bass_focus /
// drums_focus / vocal_focus), each forced to 60 / 50 / 40 / 30 keyframe
// units (1 / 2 / 3 / 4 players, 30 a second, no blend), a shot's own
// next_shot followed, then one WIN_POST shot; game_outro once the chain has
// run (MAX_WIN_LOSE_SEC 10.8 s at most; none found: at once). C: game_lost
// picks one LOSE shot (coop_lose, coop_lose01) and game_outro after it.
void App::rbBuildEndChain(bool won, float t) {
    rbEndChain_.clear(), rbEndChainIx_ = 0;
    auto nextOf = [&](const scene::CamShot* c) -> const scene::CamShot* {
        auto* b = dynamic_cast<const scene::BandCamShot*>(c);
        return b && !b->nextShot.empty() && venue_ ? venue_->find<scene::CamShot>(b->nextShot) : nullptr;
    };
    auto add = [&](const scene::CamShot* c, float forcedFrames) {
        for (int k = 0; c && k < 8; ++k, c = nextOf(c)) rbEndChain_.push_back({c, (forcedFrames > 0 ? forcedFrames : c->lengthFrames()) / 30.0f * 1000.0f});
    };
    if (won) {
        if (const scene::CamShot* pre = rbShot("WIN_PRE")) add(pre, 0);
        std::vector<std::string> parts;
        if (!vocal_) parts.push_back(parts_[0]);
        else parts.push_back("vocals");
        for (const RbSeat& seat : seats_) parts.push_back(seat.part);
        static constexpr float kForced[4] = {60, 50, 40, 30};
        const float forced = kForced[std::clamp(int(parts.size()), 1, 4) - 1];
        for (const std::string& part : parts) {
            const char* f = part == "bass" ? "bass_focus" : part == "drum" || part == "drums" ? "drums_focus" : part == "vocals" ? "vocal_focus" : "guitar_focus";
            const scene::CamShot* w = rbShot("WIN", [&](const scene::CamShot& c) { return c.flag(f) == "TRUE" || c.flag(f) == "1"; });
            if (!w) w = rbShot("WIN");
            if (w) rbEndChain_.push_back({w, forced / 30.0f * 1000.0f});
        }
        if (const scene::CamShot* post = rbShot("WIN_POST")) add(post, 0);
    } else if (const scene::CamShot* l = !CameraDirector::pickLegacy() && director_ ? director_->endPick("LOSE") : rbShot("LOSE")) {
        // Audit 3 batch 4 (rules3 6): the world's pick (list order, first
        // passing, round robin), shared with worldbase.dta's game_lost
        // pick_shot. GD09_SHOTPICK_LEGACY=1: the port's weighted pick.
        add(l, 0);
    }
    float total = 0;
    for (const auto& [c, ms] : rbEndChain_) total += ms;
    rbEndChainMs_ = std::min(total, 10800.0f);
    rbEndChainNs_ = SDL_GetTicksNS();
    if (SDL_getenv("GD09_SHOTLOG"))
        for (const auto& [c, ms] : rbEndChain_) SDL_Log("%s chain %.0f: %s (%s) %.0f ms", won ? "win" : "lose", double(t), c->name.c_str(), c->category.c_str(), double(ms));
    if (!rbEndChain_.empty()) rbStartShot(rbEndChain_.front().first, t);
}

void App::rbStepEndChain() {
    if (rbEndChain_.empty()) return;
    const float since = float(double(SDL_GetTicksNS() - rbEndChainNs_) / 1e6);
    float at = 0;
    size_t want = 0;
    for (size_t i = 0; i < rbEndChain_.size(); ++i) {
        if (since >= at) want = i;
        at += rbEndChain_[i].second;
    }
    if (want != rbEndChainIx_) {
        rbEndChainIx_ = want;
        rbStartShot(rbEndChain_[want].first, rbShotsT_);
    }
}

// GD09-107's measure (walks rb_camera_cuts / rb_camera_cuts_band: counter
// rb_camsim): each song of GD09_CAMSIM_SONGS (default the one playing) run
// through the camera alone on its own clock, 30 steps a second, from the
// intro chain to the song's end: the intro, rbShots and the director as in
// play (the band is not animated). Logs every cut (time, shot, its
// length, how long it was held, how long past its last frame) and per song
// the longest hold, the longest time past a shot's last frame (all, and
// directed / intro shots) and the venue's disabled shots picked. The game's
// song state is spent: the walk ends after it.
int App::rbCamSimRun() {
    if (!song_ || !director_ || !world_ || rbShots_.empty()) return 0;
    std::vector<std::string> ids;
    if (const char* e = SDL_getenv("GD09_CAMSIM_SONGS"); e && *e) {
        std::string list = e;
        for (size_t a = 0; a <= list.size();) {
            const size_t b = std::min(list.find(',', a), list.size());
            if (b > a) ids.push_back(list.substr(a, b - a));
            a = b + 1;
        }
    }
    if (ids.empty()) ids.push_back(info_ ? info_->id : std::string());
    rbCamSim_ = {};
    for (const std::string& id : ids) {
        std::unique_ptr<Song> other;
        if (!info_ || id != info_->id) {
            auto it = std::find_if(songs_.begin(), songs_.end(), [&](const SongInfo& s) { return s.id == id; });
            if (it == songs_.end()) {
                SDL_Log("camsim %s: no such song", id.c_str());
                continue;
            }
            try {
                other = std::make_unique<Song>(loadChart(*data_, *it, rules_));
            } catch (const std::exception& e) {
                SDL_Log("camsim %s: %s", id.c_str(), e.what());
                continue;
            }
            std::swap(other, song_);
        }
        rbResetSongShots();
        rbShotUsed_.clear();
        rbNextCamMs_ = -1e9f;
        rbWinShot_ = rbLoseShot_ = false;
        rbIntroChain_ = rbIntroShots();
        double secs = 0;
        for (const scene::CamShot* c : rbIntroChain_) secs += c->lengthFrames() / 30.0 + 0.0425;
        director_->playSequence(rbIntroChain_);
        const float start = float(-secs * 1000.0), end = song_->endMs;
        const int div = std::max(1, song_->tempo.division());
        struct Cut {
            float t;
            const scene::CamShot* shot;
        };
        std::vector<Cut> cuts;
        for (int i = 0;; ++i) {
            const float t = start + float(i) * (1000.0f / 30.0f);
            if (t >= end) break;
            world_->setClock(t / 1000.0, t >= 0 ? song_->tempo.msToTick(t) / div : t / 500.0);
            rbShots(t);
            director_->update();
            const scene::CamShot* cur = director_->shot();
            if (cur && (cuts.empty() || cuts.back().shot != cur)) cuts.push_back({t, cur});
        }
        float maxHold = 0, maxPast = 0, maxDirPast = 0, totalPast = 0;
        std::string maxHoldShot, maxPastShot;
        float maxHoldAt = 0, maxPastAt = 0;
        int disabled = 0;
        for (size_t k = 0; k < cuts.size(); ++k) {
            const Cut& c = cuts[k];
            const float to = k + 1 < cuts.size() ? cuts[k + 1].t : end;
            const float hold = to - c.t;
            const float len = c.shot->looping ? 1e9f : c.shot->lengthFrames() / 30.0f * 1000.0f;
            const float past = std::max(0.0f, hold - len - 1000.0f / 30.0f);
            const bool off = rbVenueDisabled_.count(c.shot) != 0;
            disabled += off;
            totalPast += past;
            if (hold > maxHold) maxHold = hold, maxHoldShot = c.shot->name, maxHoldAt = c.t;
            if (past > maxPast) maxPast = past, maxPastShot = c.shot->name, maxPastAt = c.t;
            if (c.shot->category.rfind("NORMAL", 0) != 0) maxDirPast = std::max(maxDirPast, past);
            SDL_Log("camsim %s cut %.0f %s (%s) len %.0f held %.0f past_end %.0f%s", id.c_str(), double(c.t), c.shot->name.c_str(), c.shot->category.c_str(),
                    double(c.shot->looping ? -1.0f : len), double(hold), double(past), off ? " DISABLED" : "");
        }
        // The directed cuts: each shot started zero_time before its event
        // (its frame at the event = zero_time, within a step).
        int onTime = 0, early = 0;
        for (const RbDirectedCut& d : rbDirectedCuts_) {
            early += d.startMs < d.eventMs - 1.0f;
            for (const Cut& c : cuts)
                if (c.shot == d.shot && std::fabs(c.t - d.startMs) <= 1000.0f / 30.0f + 1.0f) {
                    ++onTime;
                    break;
                }
        }
        SDL_Log("camsim %s: %zu directed cuts, %d started at event - zero_time (%d with zero_time > 0)", id.c_str(), rbDirectedCuts_.size(), onTime, early);
        rbCamSim_.directed += int(rbDirectedCuts_.size()), rbCamSim_.directedOnTime += onTime;
        SDL_Log("camsim %s: %zu cuts, max hold %.0f ms (%s at %.0f), max past end %.0f ms (%s at %.0f), directed/intro past end max %.0f ms, total past end %.1f s, disabled picks %d",
                id.c_str(), cuts.size(), double(maxHold), maxHoldShot.c_str(), double(maxHoldAt), double(maxPast), maxPastShot.c_str(), double(maxPastAt), double(maxDirPast),
                double(totalPast / 1000.0f), disabled);
        ++rbCamSim_.runs;
        rbCamSim_.cuts += int(cuts.size());
        rbCamSim_.disabledPicks += disabled;
        rbCamSim_.maxHoldMs = std::max(rbCamSim_.maxHoldMs, maxHold);
        rbCamSim_.maxPastEndMs = std::max(rbCamSim_.maxPastEndMs, maxPast);
        rbCamSim_.maxDirectedPastEndMs = std::max(rbCamSim_.maxDirectedPastEndMs, maxDirPast);
        if (other) std::swap(other, song_);
    }
    rbResetSongShots();
    return rbCamSim_.cuts;
}

void App::rbCutAimProbe() {
    if (!director_ || !world_ || !begun_ || !director_->hasCamera()) return;
    const scene::CamShot* cur = director_->shot();
    // A shot its predecessor's end started (inside the director's update)
    // is first framed on the next frame: this frame still shows the old one.
    if (cur != rbAimShot_) {
        rbAimShot_ = cur, rbAimFrames_ = rbCutInUpdate_ ? -1 : 0, rbAimCam0_ = director_->camera();
        rbCutInUpdate_ = false;
        return;
    }
    if (rbAimFrames_ < 0) {
        rbAimFrames_ = 0, rbAimCam0_ = director_->camera();
        return;
    }
    if (cur && rbAimFrames_ < 3 && SDL_getenv("GD09_SHOTLOG2")) {
        const gfx::Vec3 p = director_->camera().position(), q = CameraDirector::evaluate(*world_, *cur, 0.0f).position();
        SDL_Log("cut aim %s frame %d: drawn %.1f %.1f %.1f, frame 0 now %.1f %.1f %.1f", cur->name.c_str(), rbAimFrames_ + 1, double(p.x), double(p.y), double(p.z), double(q.x), double(q.y), double(q.z));
    }
    if (!cur || ++rbAimFrames_ != 2 || cur->keyframes.empty()) return;
    const gfx::Camera ev = CameraDirector::evaluate(*world_, *cur, 0.0f);
    double dot = 0;
    for (int r = 0; r < 3; ++r)
        for (int c = 0; c < 3; ++c) dot += double(ev.world.at(r, c)) * double(rbAimCam0_.world.at(r, c));
    const float deg = float(std::acos(std::clamp((dot - 1.0) / 2.0, -1.0, 1.0)) * 180.0 / 3.14159265358979);
    const gfx::Vec3 a = ev.position(), b = rbAimCam0_.position();
    const float pos = std::sqrt((a.x - b.x) * (a.x - b.x) + (a.y - b.y) * (a.y - b.y) + (a.z - b.z) * (a.z - b.z));
    ++rbAimChecks_;
    rbAimOff_ += deg > 2.0f;
    rbAimMaxDeg_ = std::max(rbAimMaxDeg_, deg), rbAimMaxPos_ = std::max(rbAimMaxPos_, pos);
    if (SDL_getenv("GD09_SHOTLOG")) SDL_Log("cut aim %s: frame 0 drawn vs posed: %.2f deg, %.2f units", cur->name.c_str(), double(deg), double(pos));
}

// gd09 C7 (r5 spec 8, world/gen/worldbase.dta): game_lost and
// game_win_camera stop the director; historical lose: transition_black.pp
// forced at rate 1; dreamscape: the first abbeyroad minivenue, the LOSE /
// WIN shot, dream_outfit '' (the historical outfits), film_16mm. The
// rooftop's game_won_finale steps on in the frame loop [I: the finale only
// on the rooftop venue]. GD09_P9GAMEOVER_LEGACY=1: none of it.
void App::p9GameOver(bool won) {
    if (!p9_ || SDL_getenv("GD09_P9GAMEOVER_LEGACY")) return;
    auto pp = [this](const char* n) { return venue_ ? venue_->find<scene::PostProc>(n) : nullptr; };
    p9_->disable();
    const bool dream = p9_->dream();
    if (!won) {
        if (!dream) {
            p9_->setForcePostProc(pp("transition_black.pp"), 1);
        } else {
            if (const std::string a = p9_->firstAbbeyroad(); !a.empty()) p9_->sceneTrigger(a);
            p9_->forceCategory("LOSE");
            p9_->setDreamOutfit("");
            p9_->setPostProcInterp(pp("film_16mm.pp"), pp("film_16mm.pp"), 0);
        }
    } else {
        if (dream) {
            if (const std::string a = p9_->firstAbbeyroad(); !a.empty()) p9_->sceneTrigger(a);
            p9_->setDreamOutfit("");
            p9_->setForcePostProc(pp("film_16mm.pp"), 1);
        }
        p9_->forceCategory(venue_ && venue_->name() == "rooftop" ? "OUTRO_FINALE" : dream ? "WIN" : "OUTRO_VENUE");
        if (venue_ && venue_->name() == "rooftop") p9FinaleAt_ = double(lastT_) / 1000.0, p9FinaleStep_ = 0;
    }
    SDL_Log("p9: game %s: director off (%s)", won ? "won" : "lost", dream ? "dreamscape" : "historical");
}

// The Beatles' song world (gd09 spec 2.2): the song milo's P9SongPref picks
// the venue; loadVenue loads the plan's milos and starts the P9Director.
bool App::p9Load(const std::string& songId) {
    const std::string path = p9::songMiloPath(*data_, songId);
    if (path.empty()) {
        SDL_Log("p9: no song milo for %s", songId.c_str());
        return false;
    }
    p9Pref_ = p9::SongPref();
    try {
        scene::MiloLibrary lib(*data_);
        const scene::Milo& m = lib.load(path);
        bool found = false;
        m.root().forEach([&](scene::Object& o) {
            if (!found && o.cls == "P9SongPref") found = p9::readSongPref(o.record, p9Pref_);
        });
        if (!found) SDL_Log("p9: %s: no readable P9SongPref", path.c_str());
    } catch (const std::exception& e) {
        SDL_Log("p9: %s: %s", path.c_str(), e.what());
        return false;
    }
    p9SongId_ = songId;
    SDL_Log("p9: song %s venue %s, %zu minivenues, %zu scenes, dreamscape_camera %#x, song_clips %s", songId.c_str(), p9Pref_.venue.c_str(),
            p9Pref_.minivenues.size(), p9Pref_.scenes.size(), p9Pref_.dreamscapeCamera, p9Pref_.songClips.c_str());
    return loadVenue("p9:" + songId, VenueVariant::Single);
}

// world_panel's milo: ../world/<v>/<v>[_mp|_coop].milo (GD09_VENUE replaces the venue).
void App::worldLoad(const std::string& path) {
    if (backdrop_) unloadVenue();  // a song: a fresh world, even in the backdrop's venue
    // The Beatles' gameplay world (gd09 spec 2.2): world/world.milo, then the
    // song's venue from its P9SongPref. The song may load after the panel:
    // then loadSong does it. GD09_P9WORLD_LEGACY=1: not loaded (black).
    if (path == "world/gen/world.milo_xbox" && !SDL_getenv("GD09_P9WORLD_LEGACY")) {
        if (info_) p9Load(info_->id);
        else p9PendingWorld_ = true;
        return;
    }
    // The music-video venues too (world/video/video_0N): half of a quickplay's
    // songs with (video_venues ...) go there (owner 12-24: "no band playing").
    for (const auto* list : {&venues::names(), &venues::videoNames()})
        for (const std::string& v : *list)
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
    // C30 (GAP-023): the intro category as this song's world enters, before
    // its intro pick sets coop_intro_category INTRO_VENUE for the next one.
    if (world_ && ui_) rbIntroCatAtLoad_ = gameCfgValue(*ui_, "intro_category").str();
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
        // Audio / Video Calibration: the highway drawn ahead by the video delay.
        const float drawT = lastT_ + float(videoOffsetMs_);
        track_->draw(canvas_.renderer(), *sceneCache_, *song_, *player_, drawT, speed);
        if (track2_ && player2_) track2_->draw(canvas_.renderer(), *sceneCache_, *song_, *player2_, drawT, speed);
        updateTouchLanes();
    } else if ((vocal_ || rbTrack_) && sceneCache_ && !debugHighway_) {
        drawRbTracks(lastT_, speed);
        if (seats_.empty() && !rbHud_) highway_.drawHud(canvas_, *player_, info_ ? info_->name : "");
    } else {
        highway_.draw(canvas_, *song_, *player_, lastT_, speed, info_ ? info_->name : "", flashes_);
    }
}

// Rock Band's tracks (wave 02: the same through the menus and --song):
// the vocal track, or the instrument's (trackpanel's TrackDir guitar /
// bass / drum).
void App::drawRbTracks(float t, float speed) {
    if (const char* tr = SDL_getenv("GD09_TRACK"); tr && *tr == '0') return;  // development aid: the venue alone
    if (!seats_.empty()) {
        // The instruments' tracks side by side under the vocals [I: RB's
        // layout per player count, track_panel.dta's positions, not read].
        std::vector<RbTrackView*> tracks;
        for (RbSeat& st : seats_)  // loaded here: the milo library comes with the song's track (prepareTrack)
            if (!st.vocal && !st.track && milos_) try {
                    auto tv = std::make_unique<RbTrackView>();
                    tv->load(*data_, *milos_, st.part);
                    st.track = std::move(tv);
                } catch (const std::exception& e) {
                    SDL_Log("band: %s track: %s", st.part.c_str(), e.what());
                    st.part += "!";  // not again
                }
        // In their places on screen (card C42: guitar, drums, bass).
        std::vector<std::pair<int, RbTrackView*>> spots;
        if (rbTrack_ && !vocal_) spots.push_back({rbTrackSpot(-1), rbTrack_.get()});
        for (size_t i = 0; i < seats_.size(); ++i)
            if (seats_[i].track) spots.push_back({rbTrackSpot(int(i)), seats_[i].track.get()});
        std::stable_sort(spots.begin(), spots.end(), [](const auto& a, const auto& b) { return a.first < b.first; });
        for (const auto& sp : spots) tracks.push_back(sp.second);
        const float n = float(tracks.size());
        // RB's HUD places the tracks under their meters (RbHudView::trackRects).
        const auto* rects = rbHud_ ? &rbHud_->trackRects() : nullptr;
        // Card C42: without own_perspective (3_player_wide) RB draws the
        // tracks through one camera side by side (RbTrackView::setBandPlace).
        const RbTrackView::Config bandCfg = rbHud_ && rbHud_->loaded() ? rbHud_->trackConfig(int(tracks.size())) : RbTrackView::Config{};
        const bool oneCamera = tracks.size() > 1 && rbHud_ && rbHud_->loaded() && !bandCfg.ownPerspective && bandCfg.xOffset > 0;
        if (tracks.size() > 1)
            for (size_t i = 0; i < tracks.size(); ++i) {
                if (oneCamera) {
                    tracks[i]->setBandPlace(float(i) - 0.5f * (n - 1), bandCfg.xOffset, bandCfg.sideAngle);
                    continue;
                }
                tracks[i]->clearBandPlace();
                tracks[i]->setScreenRect(rects && rects->size() == tracks.size() ? (*rects)[i] : std::array<float, 4>{float(i) / n, 0.6f, 1.0f / n, 0.4f});
            }
    }
    // The panel's configuration for every gem track (track_paneldir.dta
    // update / configure_tracks): the camera and y_per_second by the gem
    // players' mean difficulty [C data].
    if (rbHud_ && rbHud_->loaded()) {
        float sum = 0;
        int n = 0;
        if (rbTrack_ && !vocal_) sum += float(difficulty_), ++n;
        for (const RbSeat& st : seats_)
            if (st.track) sum += float(st.difficulty), ++n;
        const float mean = n ? sum / float(n) : 3.0f;
        // C42: the configuration of the gem tracks' count (N_player_wide).
        const RbTrackView::Config cfg = rbHud_->trackConfig(n);
        if (mean != rbTrackDiff_ || n != rbTrackCount_) {
            rbTrackDiff_ = mean, rbTrackCount_ = n;
            if (rbTrack_) rbTrack_->configure(cfg, mean);
            for (RbSeat& st : seats_)
                if (st.track) st.track->configure(cfg, mean);
        }
        auto ensure = [&](RbTrackView* tv) {
            if (tv && tv->loaded() && !tv->configured()) tv->configure(cfg, mean);
        };
        ensure(rbTrack_.get());
        for (RbSeat& st : seats_) ensure(st.track.get());
    }
    drawRbTrack0(t, speed);
    if (!seats_.empty()) drawSeats(t, speed);
    if (rbHud_) drawRbHud(t);
    else if (!seats_.empty()) drawBandHud(t);
}

// What RB's HUD shows (render/rb_hud_view.h): each gem track's player, the
// band's score, stars and crowd [C: the elements' inputs; I: the band's
// rating as the mean of the players' when several play].
RbHudView::State App::rbHudState(float t) const {
    RbHudView::State s;
    auto maxMult = [&](const std::string& part) {
        int m = 4;
        if (auto it = rules_.rb.streakMultipliers.find(part); it != rules_.rb.streakMultipliers.end())
            for (const auto& [count, mult] : it->second) m = std::max(m, mult);
        return m;
    };
    auto track = [&](const std::string& part, const Player* p, float rating, bool out, const RbBonus* bonus) {
        RbHudView::Track tr;
        tr.part = part;
        tr.introAtMs = rbIntroAt(int(s.tracks.size()));
        tr.name = "Player " + std::to_string(s.tracks.size() + 1);  // [I: RB shows the gamertag]
        tr.streak = p->streak();
        tr.streakMultiplier = p->baseMultiplier();
        tr.totalMultiplier = p->multiplier();
        tr.maxMultiplier = maxMult(part);
        tr.energy = p->starMeter();
        tr.deploying = p->starPowerActive();
        tr.rating = rating;
        tr.failed = out;
        if (bonus) {
            const float share = bonus->soloShare(t);
            tr.soloActive = share >= 0, tr.soloPercent = share >= 0 ? int(share * 100) : 0;
            // Development aid (GD09_SHOTLOG): the solo windows as the HUD sees them.
            if (static bool was = false; SDL_getenv("GD09_SHOTLOG") && tr.soloActive != was) {
                was = tr.soloActive;
                SDL_Log("hud: %s solo %s at %.0f ms", part.c_str(), was ? "start" : "end", double(t));
            }
            tr.soloResults = bonus->solosDone(), tr.soloToken = bonus->lastSoloToken(), tr.soloPoints = bonus->lastSoloPoints();
        }
        s.tracks.push_back(tr);
    };
    std::vector<int> spotOf;  // C42: each track's place on screen
    if (!vocal_) track(parts_[0], player_.get(), player_->rockMeter(), player0Out_, rbBonus_.get()), spotOf.push_back(rbTrackSpot(-1));
    for (size_t i = 0; i < seats_.size(); ++i)
        if (const RbSeat& st = seats_[i]; !st.vocal && st.player)
            track(st.part, st.player.get(), st.rating, st.out, st.bonus.get()), spotOf.push_back(rbTrackSpot(int(i)));
    // The panel's gem track order is the places (player names kept).
    if (spotOf.size() == s.tracks.size()) {
        std::vector<RbHudView::Track> placed(s.tracks.size());
        for (size_t k = 0; k < s.tracks.size(); ++k) placed[size_t(std::clamp(spotOf[k], 0, int(s.tracks.size()) - 1))] = s.tracks[k];
        for (size_t k = 0; k < placed.size(); ++k) {
            placed[k].introAtMs = rbIntroAt(int(k));
            if (placed.size() > 1 && !envOn("GD09_BANDINTRO_LEGACY")) placed[k].labelAtMs = rbExtendMs_;
        }
        s.tracks = std::move(placed);
    }
    s.vocals = vocal_ != nullptr;
    for (const RbSeat& st : seats_) s.vocals = s.vocals || st.vocal != nullptr;
    // C45: the vocalist's crowd meter icon.
    if (vocal_) s.vocalRating = vocalRating_;
    for (const RbSeat& st : seats_)
        if (st.vocal) s.vocalRating = st.rating, s.vocalFailed = st.out;
    s.participants = 1 + int(seats_.size());
    s.bandScore = seats_.empty() ? player_->score() : gameCounter(0, "band_score");
    s.stars = rbStarProgress(player_.get());
    float sum = 0;
    int n = 0;
    if (!vocal_) sum += player_->rockMeter(), ++n;
    for (const RbSeat& st : seats_) sum += st.rating, ++n;
    if (vocal_) sum += vocalRating_, ++n;
    s.crowd = n ? std::clamp(sum / float(n), 0.0f, 1.0f) : 0.5f;
    // The excitement 0..4 by fifths of the meter (kExcitementPeak 4) [I].
    s.excitement = std::clamp(int(s.crowd * 5.0f), 0, 4);
    s.bandMultiplier = 1;
    for (const RbHudView::Track& tr : s.tracks)
        if (tr.deploying) s.bandMultiplier = std::max(s.bandMultiplier, tr.totalMultiplier / std::max(1, tr.streakMultiplier));
    s.lost = songLost();
    // Audit 3 B1: the won state (game_won.trig, the crowd meter's exit);
    // GD09_ENDHUD_LEGACY=1: never set (as before).
    s.won = (wonSent_ || exploded_) && !songLost() && !SDL_getenv("GD09_ENDHUD_LEGACY");
    // Audit 3 A5: the box stays from the [coda] to the song-end cut, with
    // the result (GD09_BRE_LEGACY=1: gone once banked).
    s.coda = rbBonus_ && rbBonus_->inCoda(t) && (!rbBonus_->codaBanked() || !RbBonus::breLegacy());
    s.codaResult = rbBonus_ ? (rbBonus_->codaBanked() ? 1 : rbBonus_->codaLost() ? -1 : 0) : 0;
    s.codaScore = rbBonus_ ? rbBonus_->codaPot() : 0;
    s.tempo = song_ ? &song_->tempo : nullptr;  // the triggers' beat rates (render/anim_rate.h)
    // Card C48: the Unison bonus banner (RbHudView): the unison phrase (an
    // Overdrive phrase every gem player has, unison_) from its first gem to
    // 3 s after its last, captured by all (1) or broken by one (-1).
    {
        std::vector<std::pair<std::string, const Player*>> gem;
        if (!vocal_) gem.push_back({parts_[0], player_.get()});
        for (const RbSeat& st : seats_)
            if (!st.vocal && st.player) gem.push_back({st.part, st.player.get()});
        if (gem.size() >= 2 && song_)
            for (const auto& [tick, counts] : unison_) {
                if (counts.second < int(gem.size())) continue;
                float startMs = 1e30f, endMs = -1e30f;
                bool broken = false;
                for (const auto& [part, p] : gem) {
                    const Chart& c = p->chart();
                    for (size_t ph = 0; ph < c.phrases.size(); ++ph) {
                        const StarPhrase& sp = c.phrases[ph];
                        if (sp.startTick != tick || sp.firstGem < 0 || sp.lastGem < 0) continue;
                        startMs = std::min(startMs, c.gems[size_t(sp.firstGem)].ms);
                        endMs = std::max(endMs, c.gems[size_t(sp.lastGem)].ms + c.gems[size_t(sp.lastGem)].durationMs);
                        broken = broken || !p->phraseIntact(int(ph));
                    }
                }
                if (t < startMs || t > endMs + 3000.0f) continue;
                s.unisonId = tick;
                s.unisonResult = counts.first >= counts.second ? 1 : broken ? -1 : 0;
                // The icons in the panel's gem track order (the places).
                for (const RbHudView::Track& tr : s.tracks) s.unisonParts.push_back(tr.part);
                if (envOn("GD09_UNISON_LOG")) {
                    static int logged = -1;
                    if (logged != tick) logged = tick, SDL_Log("unison phrase tick %d: %.0f .. %.0f ms", tick, double(startMs), double(endMs));
                }
            }
    }
    // C30 (GAP-022): the title card's texts and whether the mode shows it
    // (modes.dta show_mtv_overlay: defaults TRUE) [C data].
    if (info_) s.songName = info_->name, s.songArtist = info_->artist, s.songMaster = info_->master;
    if (ui_) {
        const Value v = gameCfgValue(*ui_, "show_mtv_overlay");
        s.mtvOverlay = v.isText() ? v.s == "TRUE" : v.truthy();
    }
    s.paused = paused_;
    return s;
}

void App::drawRbHud(float t) {
    if (const char* h = SDL_getenv("GD09_HUD"); h && *h == '0') return;  // development aid: the track alone
    canvas_.flush();
    if (rbHud_->introAt() != rbExtendMs_) rbHud_->reset(rbExtendMs_, song_ ? &song_->tempo : nullptr);
    const RbHudView::State st = rbHudState(t);
    rbHud_->draw(canvas_.renderer(), *sceneCache_, st, t);
    // The walks (or GD09_HUD_PROBE=1): a probe at 15 s and every 20 s after,
    // on the next frame, under its picture.
    if ((walk_ || envOn("GD09_HUD_PROBE")) && t >= rbHudNextProbeMs_ && rbHudProbes_ < 6 && !paused_) {
        rbHudProbeDue_ = true;
        rbHudNextProbeMs_ = t + 20000;
        // The values now: what the elements show against the players' state.
        int errors = 0;
        auto fmt = [](int n) {
            std::string d = std::to_string(std::max(0, n)), out;
            for (size_t i = 0; i < d.size(); ++i) out += (i > 0 && (d.size() - i) % 3 == 0 ? "," : ""), out += d[i];
            return out;
        };
        const RbHudView::Shown sh = rbHud_->shown(0);
        const int score = seats_.empty() ? player_->score() : gameCounter(0, "band_score");
        if (sh.score != fmt(score)) ++errors;
        std::string mult;
        if (!st.tracks.empty()) {
            const RbHudView::Track& t0 = st.tracks[0];
            const Player* p0 = vocal_ ? seats_.front().player.get() : player_.get();
            if (t0.totalMultiplier > 1) mult = std::to_string(p0 ? p0->multiplier() : 0) + "x";
            if (sh.multiplier != mult) ++errors;
            if (std::fabs(sh.energyFrame - (p0 ? p0->starMeter() : -1)) > 0.001f) ++errors;
        }
        if (std::fabs(sh.crowdFrame - st.crowd) > 0.001f) ++errors;
        SDL_Log("rb hud values at %.0f ms: score '%s' (player %d), multiplier '%s' (player '%s'), Overdrive frame %.3f (player %.3f), "
                "crowd frame %.3f (band %.3f), wipe %.2f: %d errors",
                double(t), sh.score.c_str(), score, sh.multiplier.c_str(), mult.c_str(), double(sh.energyFrame),
                double(st.tracks.empty() ? -1.0f : st.tracks[0].energy), double(sh.crowdFrame), double(st.crowd), double(sh.wipeFrame), errors);
        rbHudValueErrors_ += errors;
    }
}

void App::rbProbes() {
    static const bool meterOn = envOn("GD09_METER_PROBE"), tailOn = envOn("GD09_TAIL_PROBE"), crowdOn = envOn("GD09_CROWD_PROBE");
    if (!meterOn && !tailOn && !crowdOn) return;
    if (!sceneCache_ || paused_) return;
    canvas_.flush();
    gfx::Renderer& r = canvas_.renderer();
    const float key[4] = {1, 0, 1, 1};
    // The picture's pixels other than the magenta it was cleared to.
    struct Px {
        long n = 0;
        double luma = 0, chroma = 0;
    };
    auto measure = [&](bool overBlack = false) {
        Px p;
        SDL_Surface* raw = canvas_.readPixels();
        SDL_Surface* c = raw ? SDL_ConvertSurface(raw, SDL_PIXELFORMAT_RGBA32) : nullptr;
        if (raw) SDL_DestroySurface(raw);
        if (!c) return p;
        for (int y = 0; y < c->h; ++y) {
            const uint8_t* row = static_cast<const uint8_t*>(c->pixels) + size_t(y) * size_t(c->pitch);
            for (int x = 0; x < c->w; ++x) {
                const uint8_t* q = row + size_t(x) * 4;
                if (overBlack ? std::max({q[0], q[1], q[2]}) <= 24 : 255 - q[0] + q[1] + 255 - q[2] <= 24) continue;
                const int mx = std::max({q[0], q[1], q[2]}), mn = std::min({q[0], q[1], q[2]});
                ++p.n, p.luma += 0.2126 * q[0] + 0.7152 * q[1] + 0.0722 * q[2], p.chroma += mx > 0 ? double(mx - mn) / mx : 0.0;
            }
        }
        SDL_DestroySurface(c);
        if (p.n) p.luma /= double(p.n), p.chroma /= double(p.n);
        return p;
    };
    // The draw-order checks from the last frame (render/rb_track_view.h, rb_hud_view.h).
    if (rbTrack_ && !vocal_ && !rbTrack_->drawOrder().empty()) {
        const std::vector<std::string> want = rbTrack_->expectedDrawOrder(), &got = rbTrack_->drawOrder();
        int err = int(std::max(want.size(), got.size()) - std::min(want.size(), got.size()));
        for (size_t i = 0; i < std::min(want.size(), got.size()); ++i) err += want[i] != got[i];
        if (err && rbProbe_.trackOrderErrors == 0) {
            std::string w, g;
            for (const auto& n : want) w += " " + n;
            for (const auto& n : got) g += " " + n;
            SDL_Log("rb probe: track draw order\n  data:%s\n  drawn:%s", w.c_str(), g.c_str());
        }
        rbProbe_.trackOrderErrors = std::max(rbProbe_.trackOrderErrors, err);
        rbProbe_.trackOrderParts = std::max(rbProbe_.trackOrderParts, int(want.size()));
        rbProbe_.starTails += rbTrack_->starTails(), rbProbe_.starTailsWrong += rbTrack_->starTails() - rbTrack_->starTailsBonus();
    }
    if (rbHud_) {
        rbProbe_.hudOrderInversions = std::max(rbProbe_.hudOrderInversions, rbHud_->drawOrderInversions());
        rbProbe_.hudOrderDirs = std::max(rbProbe_.hudOrderDirs, rbHud_->drawOrderDirs());
    }
    // The Overdrive meter (star_power_01) alone, every frame: its luma; a
    // jump is a change of more than 6% of the brightest seen. be_ready's
    // be_color_pulse loops once a beat (k1_fpb): at most one jump a beat.
    if (meterOn && rbHud_ && begun_) {
        r.device().clear(key, true);
        rbHud_->drawOnly(r, *sceneCache_, "star_power_01");
        const Px p = measure();
        auto& m = rbProbe_.meter;
        if (p.n > 0) m.emplace_back(lastT_, float(p.luma));
        if (m.size() > 240) m.erase(m.begin());
        rbProbe_.meterFrames = int(m.size());
        float hi = 0;
        for (const auto& e : m) hi = std::max(hi, e.second);
        // A flicker: a jump straight back (up then down, or down then up, on
        // the next frame). The pulse's wrap is one jump, then a slope that
        // may fall up to 40% of the brightest a beat (be_color_pulse's keys:
        // 0.99 0.80 0.21 -> 0.69 0.53 0.01), so a step counts as a jump past
        // 6% plus that slope over the step's beats (slow frames under load).
        int jumps = 0, flickers = 0;
        auto jump = [&](size_t i) {
            const double beats = song_ ? gfx::beatAt(&song_->tempo, m[i].first) - gfx::beatAt(&song_->tempo, m[i - 1].first) : 0.0;
            return std::fabs(m[i].second - m[i - 1].second) > hi * float(0.06 + 0.4 * std::max(0.0, beats));
        };
        for (size_t i = 1; i < m.size(); ++i) {
            if (!jump(i)) continue;
            ++jumps;
            const float d = m[i].second - m[i - 1].second;
            if (i + 1 < m.size() && jump(i + 1)) flickers += (m[i + 1].second - m[i].second > 0) != (d > 0);
        }
        rbProbe_.meterJumps = jumps, rbProbe_.meterFlickers = flickers;
        rbProbe_.meterBeats = m.size() > 1 && song_ ? int(std::ceil(gfx::beatAt(&song_->tempo, m.back().first) - gfx::beatAt(&song_->tempo, m.front().first))) : 0;
    }
    // The star tails alone (the last frame's) over black (they add), their
    // chroma: tail_bonus.mat's track_flash_style.tex is near white.
    if (tailOn && rbTrack_ && !vocal_ && rbTrack_->starTails() > 0) {
        const float black[4] = {0, 0, 0, 1};
        r.device().clear(black, true);
        rbTrack_->drawLastTails(r, *sceneCache_, true);
        const Px p = measure(true);
        if (p.n > 50) rbProbe_.tailPx = int(p.n), rbProbe_.tailChromaPct = int(std::lround(p.chroma * 100));
    }
    // The audience alone through the shot's camera, every 30th frame.
    if (crowdOn && venueView_ && ++rbProbe_.crowdFrames % 30 == 0) {
        r.device().clear(key, true);
        int x = 0, y = 0, w = 0, h = 0;
        r.pictureRect(x, y, w, h);
        venueView_->setOnlyCrowd(true);
        venueView_->draw(r, w, h, false);
        venueView_->setOnlyCrowd(false);
        const Px p = measure();
        rbProbe_.crowdPx = int(p.n), rbProbe_.crowdPxMax = std::max(rbProbe_.crowdPxMax, int(p.n)), ++rbProbe_.crowdProbes;
        rbProbe_.crowdCharsMax = std::max(rbProbe_.crowdCharsMax, venueView_->crowdView().charactersDrawn());
        SDL_Log("crowd probe: %s %s: %ld px, %d characters drawn", venue_ ? venue_->name().c_str() : "-",
                director_ && director_->shot() ? director_->shot()->name.c_str() : "-", p.n, venueView_->crowdView().charactersDrawn());
    }
    r.device().clear(nullptr, true);
    if (static int n = 0; (meterOn || tailOn) && ++n % 300 == 0)
        SDL_Log("rb probe at %.0f ms: Overdrive meter %d frames, %d jumps (%d straight back) over %d beats; star tails %d (%d not tail_bonus.mat), "
                "chroma %d%% over %d px; track draw order %d off of %d; HUD %d pairs out of draw order in %d directories",
                double(lastT_), rbProbe_.meterFrames, rbProbe_.meterJumps, rbProbe_.meterFlickers, rbProbe_.meterBeats, rbProbe_.starTails, rbProbe_.starTailsWrong,
                rbProbe_.tailChromaPct, rbProbe_.tailPx, rbProbe_.trackOrderErrors, rbProbe_.trackOrderParts, rbProbe_.hudOrderInversions,
                rbProbe_.hudOrderDirs);
}

void App::rbHudProbe() {
    rbHudProbeDue_ = false;
    if (!rbHud_ || !sceneCache_) return;
    canvas_.flush();
    gfx::Renderer& r = canvas_.renderer();
    // Cleared to magenta, which no HUD part draws: dark parts count too.
    const float black[4] = {0, 0, 0, 1}, key[4] = {1, 0, 1, 1};
    int worst = 0, boxes = 0;
    for (const RbHudView::Box& e : rbHud_->expectedBoxes()) {
        r.device().clear(key, true);
        rbHud_->drawOnly(r, *sceneCache_, e.name);
        SDL_Surface* raw = canvas_.readPixels();
        SDL_Surface* c = raw ? SDL_ConvertSurface(raw, SDL_PIXELFORMAT_RGBA32) : nullptr;
        if (raw) SDL_DestroySurface(raw);
        if (!c) continue;
        int x0 = c->w, y0 = c->h, x1 = -1, y1 = -1;
        for (int y = 0; y < c->h; ++y) {
            const uint8_t* row = static_cast<const uint8_t*>(c->pixels) + size_t(y) * size_t(c->pitch);
            for (int x = 0; x < c->w; ++x) {
                const uint8_t* px = row + size_t(x) * 4;
                if (255 - px[0] + px[1] + 255 - px[2] > 24) x0 = std::min(x0, x), x1 = std::max(x1, x), y0 = std::min(y0, y), y1 = std::max(y1, y);
            }
        }
        const float sx = 1280.0f / float(c->w), sy = 720.0f / float(c->h);
        SDL_DestroySurface(c);
        int err = 999;
        float dx0 = 0, dy0 = 0, dx1 = 0, dy1 = 0;
        if (x1 >= 0) {
            dx0 = float(x0) * sx, dy0 = float(y0) * sy, dx1 = float(x1 + 1) * sx, dy1 = float(y1 + 1) * sy;
            // A side past the meshes' box may reach the glows' (Box::ox0..oy1, GD09-087).
            auto side = [](float drawn, float box, float glow, bool low) {
                const bool out = low ? drawn < box : drawn > box;
                return out ? std::max(0.0f, low ? glow - drawn : drawn - glow) : std::fabs(drawn - box);
            };
            err = e.strict ? int(std::lround(std::max({side(dx0, e.x0, e.ox0, true), side(dy0, e.y0, e.oy0, true), side(dx1, e.x1, e.ox1, false),
                                                       side(dy1, e.y1, e.oy1, false)})))
                           : int(std::lround(std::max({0.0f, e.x0 - dx0, e.y0 - dy0, dx1 - e.x1, dy1 - e.y1})));  // inside the box
        }
        SDL_Log("rb hud box %-20s expected %4.0f %4.0f - %4.0f %4.0f  drawn %4.0f %4.0f - %4.0f %4.0f  off %d px%s (%s)%s", e.name.c_str(), double(e.x0),
                double(e.y0), double(e.x1), double(e.y1), double(dx0), double(dy0), double(dx1), double(dy1), err, e.strict ? "" : " outside",
                rbHud_->configuration().c_str(),
                e.ox0 < e.x0 || e.oy0 < e.y0 || e.ox1 > e.x1 || e.oy1 > e.y1
                    ? (" glow to " + std::to_string(int(e.ox0)) + " " + std::to_string(int(e.oy0)) + " - " + std::to_string(int(e.ox1)) + " " + std::to_string(int(e.oy1))).c_str()
                    : "");
        worst = std::max(worst, err);
        ++boxes;
    }
    // The now bar (GD09-064): a gem in each lane at the now bar, alone, then
    // with every HUD element shown drawn over it as the game draws them; the
    // share of the gems' pixels the HUD covers. 0.0.6's track sat under the
    // Overdrive meter and the multiplier (the panel's camera was not applied).
    if (rbTrack_ && !vocal_ && rbTrack_->configured()) {
        auto grab = [&]() {
            SDL_Surface* raw = canvas_.readPixels();
            SDL_Surface* c = raw ? SDL_ConvertSurface(raw, SDL_PIXELFORMAT_RGBA32) : nullptr;
            if (raw) SDL_DestroySurface(raw);
            return c;
        };
        r.device().clear(key, true);
        const int lanes = rbTrack_->drawNowBarGems(r, *sceneCache_);
        SDL_Surface* a = grab();
        r.device().clear(key, true);
        rbTrack_->drawNowBarGems(r, *sceneCache_);
        for (const RbHudView::Box& e : rbHud_->expectedBoxes()) rbHud_->drawOnly(r, *sceneCache_, e.name);
        SDL_Surface* b = grab();
        if (a && b && a->w == b->w && a->h == b->h) {
            long gem = 0, covered = 0;
            int gy0 = a->h, gy1 = -1;
            for (int y = 0; y < a->h; ++y) {
                const uint8_t* ra = static_cast<const uint8_t*>(a->pixels) + size_t(y) * size_t(a->pitch);
                const uint8_t* rb = static_cast<const uint8_t*>(b->pixels) + size_t(y) * size_t(b->pitch);
                for (int x = 0; x < a->w; ++x) {
                    const uint8_t* pa = ra + size_t(x) * 4;
                    const uint8_t* pb = rb + size_t(x) * 4;
                    if (255 - pa[0] + pa[1] + 255 - pa[2] <= 24) continue;  // magenta: no gem here
                    ++gem, gy0 = std::min(gy0, y), gy1 = std::max(gy1, y);
                    if (std::abs(pa[0] - pb[0]) + std::abs(pa[1] - pb[1]) + std::abs(pa[2] - pb[2]) > 24) ++covered;
                }
            }
            const int pct = gem ? int(std::lround(100.0 * double(covered) / double(gem))) : 100;
            SDL_Log("rb now bar: %d lanes, %ld gem px (rows %d..%d of %d, now bar at %.3f), %ld under the HUD (%d%%)", lanes, gem, gy0, gy1, a->h,
                    double(rbTrack_->nowBarScreenY()), covered, pct);
            rbNowBarGemPx_ = gem ? int(gem) : 0;
            rbNowBarCoverPct_ = std::max(rbNowBarCoverPct_, pct);
        }
        if (a) SDL_DestroySurface(a);
        if (b) SDL_DestroySurface(b);
    }
    r.device().clear(black, true);
    ++rbHudProbes_;
    rbHudBoxes_ = boxes;
    rbHudBoxErrPx_ = std::max(rbHudBoxErrPx_, worst);
}

void App::drawRbTrack0(float t, float speed) {
    if (vocal_) {
        VocalTrackView::State vs;
        vs.t = t + float(videoOffsetMs_);
        vs.voicePitch = voicePitch_, vs.loudness = voiceLoud_;
        vs.lastRating = vocalRatingName_, vs.lastRatingMs = vocalRatingMs_;
        vs.milos = milos_.get(), vs.cache = sceneCache_.get();  // RB2's vocal track scene (C10)
        vs.overdriveActive = vocal_->overdriveActive(), vs.overdrive = vocal_->overdrive();
        vs.gemTracks = int(std::count_if(seats_.begin(), seats_.end(), [](const RbSeat& q) { return !q.vocal; }));
        vs.introAtMs = rbExtendMs_, vs.danger = !player0Out_ && vocalRating_ < 0.33f;  // C42
        harmonyParts(vs, harmony_);
        vocalView_.draw(canvas_, song_->vocals, *vocal_, vs);
        return;
    }
    if (!rbTrack_) return;
    if (rbTrack_->part() != parts_[0] && milos_) try {
            auto rb = std::make_unique<RbTrackView>();
            rb->load(*data_, *milos_, parts_[0]);
            rbTrack_ = std::move(rb);
        } catch (const std::exception& e) {
            SDL_Log("RB's %s track: %s", parts_[0].c_str(), e.what());
        }
    RbTrackView::PlayerView pv;
    const Player* p = player_.get();
    pv.chart = &p->chart();
    pv.labelHud = rbHud_ && rbHud_->loaded() ? rbHud_.get() : nullptr;  // card C6
    pv.hit = [p](int i) { return p->gemHit(i) || !p->owned(i); };
    pv.missed = [p, t](int i) { return !p->gemHit(i) && p->chart().gems[size_t(i)].ms < t - 150.0f; };  // [I] the miss window
    pv.phraseIntact = [p](int ph) { return p->phraseIntact(ph); };
    pv.overdriveActive = p->starPowerActive();
    pv.heldGem = p->sustainGem();
    pv.whammy = p->whammyBar();
    pv.heldFrets = p->heldFrets();
    pv.baseMultiplier = p->baseMultiplier();
    pv.struck = [p](int i) { return p->gemHit(i); };
    pv.soloActive = rbBonus_ && rbBonus_->soloShare(t) >= 0;
    if (rbBonus_) pv.fills = &rbBonus_->shownFills();
    if (rbBonus_ && rbBonus_->hasCoda() && !RbBonus::breLegacy()) {
        pv.codaStartMs = rbBonus_->codaStartMs(), pv.codaEndMs = rbBonus_->codaLanesEndMs();
        for (int l = 0; l < 5; ++l) pv.codaStruck[size_t(l)] = rbBonus_->codaLaneStruck(l);
    }
    pv.failed = songLost();  // the track retracts (GAP-035)
    pv.won = wonSent_ || exploded_;
    // Drums keep native lanes (0 kick .. 4 green): the gem bit is the track
    // lane directly (laneOfBit's default identity).
    rbTrack_->setLefty(input_.lefty(0));
    rbTrack_->setIntroAt(rbIntroAt(rbTrackSpot(-1)));
    rbTrack_->draw(canvas_.renderer(), *sceneCache_, *song_, pv, t + float(videoOffsetMs_), speed);
    ++rbTrackFrames_;
    if (!rbHud_) drawRbNotices(t);
}

// The bonuses' notices over the track [I: RB shows them with the track's
// own widgets (track/gen/player_feedback.milo), not ported yet].
void App::drawRbNotices(float t) {
    if (!rbBonus_) return;
    canvas_.flush();
    const float share = rbBonus_->soloShare(t);
    if (share >= 0) {
        char b[48];
        std::snprintf(b, sizeof b, "SOLO! %d%%", int(share * 100));
        canvas_.textCentered(kScreenW * 0.5f, 200, 3, {120, 200, 255, 255}, b);
    }
    if (rbBonus_->fillActive(t)) canvas_.textCentered(kScreenW * 0.5f, 200, 3, {255, 200, 80, 255}, "FILL! HIT THE CRASH");
    if (rbBonus_->inCoda(t) && !rbBonus_->codaBanked()) {
        char b[48];
        std::snprintf(b, sizeof b, "BIG ROCK ENDING %d", rbBonus_->codaPot());
        canvas_.textCentered(kScreenW * 0.5f, 200, 3, {255, 120, 60, 255}, b);
    }
    for (const RbBonus::Notice& n : rbBonus_->notices())
        if (t - n.ms >= 0 && t - n.ms < 2500) canvas_.textCentered(kScreenW * 0.5f, 250, 3, {255, 235, 120, 255}, n.text);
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
    musicPending_ = Music::None;
    musicLoader_.cancel();
}

// The stream musicLoader_ opened, played once it is ready (GD09-073).
void App::pollMusic() {
    std::string key;
    std::unique_ptr<LoopSource> src = musicLoader_.poll(key);
    if (!src) return;
    const Music kind = musicPending_;
    musicPending_ = Music::None;
    if (player_ || kind == Music::None) return;
    std::vector<Mixer::Track> tracks(static_cast<size_t>(src->channels()));
    if (kind == Music::Preview) {
        auto it = std::find_if(songs_.begin(), songs_.end(), [&](const SongInfo& s) { return "preview:" + s.id == key; });
        if (it == songs_.end()) return;
        tracks = mixerTracks(it->audio);
    } else if (kind == Music::Menu) {
        const int ch = src->channels();
        for (int c = 0; c < ch; ++c) tracks[size_t(c)].pan = ch == 2 ? (c == 0 ? -1.0f : 1.0f) : 0.0f, tracks[size_t(c)].volume = 0.25f;  // -12 dB
    } else {
        // Channels 0 / 2 left, 1 / 3 right (CreditsPanel 0x8229B310) [C].
        for (size_t c = 0; c < tracks.size(); ++c) tracks[c].pan = c % 2 ? 1.0f : -1.0f, tracks[c].volume = 0.8f;
    }
    mixer_.play(std::move(src), tracks, 0);
    music_ = kind;
    ++musicPlays_;
    if (kind == Music::Preview) markFrame("preview_play");
}

void App::songPreview(const std::string& songId) {
    if (player_) return;
    if (songId.empty()) {
        if (music_ == Music::Preview || musicPending_ == Music::Preview) stopMusic();
        return;
    }
    auto it = std::find_if(songs_.begin(), songs_.end(), [&](const SongInfo& s) { return s.id == songId; });
    if (it == songs_.end() || !data_) return;
    if (it->foreign()) {
        // A foreign song's audio is on its own disc and has NO disc mogg path
        // (info.audio.moggPath is empty), so the async disc loader cannot open
        // it — requesting the empty path logged "File not in archive" EVERY
        // frame. Open it from the shared reader and loop its preview window
        // directly, like GH2's host does. Cheap enough once the overlay's hover
        // has settled (the panel debounces, so this runs once per song).
        musicLoader_.cancel();  // drop any native preview still opening
        if (music_ == Music::Preview || musicPending_ == Music::Preview) stopMusic();
        musicPending_ = Music::None;
        try {
            std::unique_ptr<AudioSource> s = loadForeignAudio(foreignLib_, *it);
            if (!s) return;
            double pStart = it->previewStartMs, pEnd = it->previewEndMs;
            // A foreign song whose reader exposes no preview window (GH3 keeps
            // its offsets in compiled QB) would preview from frame 0 — the quiet
            // intro, which reads as "no preview". Pick a slice a third of the way
            // in, clamped to the song's length (loop the whole of a short one).
            if (pStart <= 0 && pEnd <= 0) {
                const uint64_t len = s->lengthFrames();
                const double sr = s->sampleRate() > 0 ? double(s->sampleRate()) : 44100.0;
                if (len > 0) {
                    const double totalMs = double(len) * 1000.0 / sr;
                    pStart = std::min(30000.0, totalMs * 0.33);
                    pEnd = std::min(totalMs - 500.0, pStart + 20000.0);
                    if (pEnd <= pStart) pStart = pEnd = 0;  // very short: loop the whole song
                }
            }
            auto loop = std::make_unique<LoopSource>(std::move(s), pStart, pEnd, 1000);
            mixer_.play(std::move(loop), mixerTracks(it->audio), 0);
            music_ = Music::Preview;
            ++musicPlays_;
            markFrame("preview_play");
        } catch (const std::exception& e) {
            SDL_Log("song_preview %s: %s", songId.c_str(), e.what());
        }
        return;
    }
    // The (preview a b) section with a 1 s fade in and out [I: GH2's fade times].
    musicLoader_.request(*data_, {"preview:" + songId, it->audio.moggPath, it->previewStartMs, it->previewEndMs, 1000});
    musicPending_ = Music::Preview;
    markFrame("preview");
}

void App::menuMusic(bool on) {
    if (player_) return;
    if (!on) {
        if (music_ == Music::Menu || musicPending_ == Music::Menu) stopMusic();
        return;
    }
    if (music_ == Music::Menu || musicPending_ == Music::Menu || !data_) return;
    // Rock Band 2's config/synth.dta (metamusic (volume -12.0) (fade_time 2.0)
    // (music shellmusic_aceofspades ...)) [C data]: a random loop from
    // sfx/streams (all twelve are on the disc) [I: the fade-in is not applied].
    // C14: this was Rock Band 1's list (shellmusic_29fingers ...), none of
    // which is on Rock Band 2's disc, so the menus were silent.
    // The Beatles: Rock Band's config/synth.dta (metamusic (music
    // (shellmusic_variation1) .. (shellmusic_variation13))) [C data]: the
    // Rock Band 2 names are not on its disc (the menus were silent).
    // (storymusic's shellmusic_chapterN is the story's, not played yet.)
    static const char* const kLoops[] = {"shellmusic_variation1", "shellmusic_variation2", "shellmusic_variation3",
                                         "shellmusic_variation4", "shellmusic_variation5", "shellmusic_variation6",
                                         "shellmusic_variation7", "shellmusic_variation8", "shellmusic_variation9",
                                         "shellmusic_variation10", "shellmusic_variation11", "shellmusic_variation12",
                                         "shellmusic_variation13"};
    const std::string name = kLoops[SDL_GetTicks() % (sizeof kLoops / sizeof kLoops[0])];
    musicLoader_.request(*data_, {"menu:" + name, "sfx/streams/" + name + ".mogg", 0, 0, 0});
    musicPending_ = Music::Menu;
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
        if (music_ == Music::Credits || musicPending_ == Music::Credits) stopMusic();
        return;
    }
    if (!data_) return;
    musicLoader_.request(*data_, {"credits", "sfx/streams/credits.mogg", 0, 0, 0});
    musicPending_ = Music::Credits;
}

void App::playMovie(const std::string& name) {
    // Enhanced > Skip Intro: only the boot's intro (intro_movie_screen); Bonus
    // Videos and the rest still play.
    if (skipBootIntro_ && ui_ && ui_->currentScreen() == "intro_movie_screen") {
        SDL_Log("skip intro: movie %s skipped", name.c_str());
        return;
    }
    stopMusic();
    if (name.empty() || !data_) return;
    // Audit 3 F3 (A3-003): the attract screen's overlay (attract_overlay.milo:
    // the small logo and PRESS START) over the whole attract video.
    // GD09_ATTRACTOVERLAY_LEGACY=1: none.
    const bool overlay = ui_ && ui_->currentScreen() == "attract_screen" && !SDL_getenv("GD09_ATTRACTOVERLAY_LEGACY");
    if (overlay) setMovieOverlay([this] { ui_->drawMovieOverlay(); });
    static const bool tickLegacy = SDL_getenv("GD09_MOVIETICK_LEGACY") != nullptr;
    if (!tickLegacy) setMovieTick([this] { return movieTick(); });
    if (::playMovie(*data_, name, canvas_, mixer_, input_) == WmvPlayer::Result::Quit) running_ = false;
    if (!tickLegacy) setMovieTick({});
    if (overlay) setMovieOverlay({});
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
    if (!SDL_getenv("GD09_LEFTY")) input_.setLefty(lefty0, lefty1);
}

// ---- the Enhanced Options (ui/enhanced_panel.h)

namespace {

std::string enhancedPath() {
    const char* dir = SDL_getenv("GD09_SAVE_DIR");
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
        if (j.type != Json::Type::Object || j["format"].str() != "gd09-enhanced") return;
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
    // GD09_WALK_MOVIES=1 (the skip_intro walk): the videos play.
    if (!SDL_getenv("GD09_WALK_MOVIES")) SDL_setenv_unsafe("GD09_SKIP_MOVIES", "1", 1);
    static std::string dir;
    if (!dir.empty()) return;
    // GD09_WALK_SAVE_DIR=<dir>: that folder kept as it is (C12's options_reload reads the options walk's save).
    if (const char* keep = SDL_getenv("GD09_WALK_SAVE_DIR"); keep && *keep) {
        dir = std::string(keep) + "/";
        std::filesystem::create_directories(dir);
        SDL_setenv_unsafe("GD09_SAVE_DIR", dir.c_str(), 1);
        return;
    }
    // SDL's ticks before SDL_Init are nanoseconds from the first call (all
    // walks ~130 ms): parallel or earlier walks could share or reuse a folder
    // (another walk's controllers.json or save). A random name, emptied.
    std::random_device rd;
    char tag[32];
    std::snprintf(tag, sizeof tag, "%08x%08x", unsigned(rd()), unsigned(rd()));
    dir = (std::filesystem::temp_directory_path() / ("gd09-walk-" + std::to_string(SDL_GetTicksNS()) + "-" + tag)).string() + "/";
    std::error_code ec;
    std::filesystem::remove_all(dir, ec);
    std::filesystem::create_directories(dir);
    SDL_setenv_unsafe("GD09_SAVE_DIR", dir.c_str(), 1);
    // GD09_WALK_ENHANCED_SEED=<json>: the walk's enhanced.json before the game reads it.
    if (const char* seed = SDL_getenv("GD09_WALK_ENHANCED_SEED"); seed && *seed) std::ofstream(dir + "enhanced.json") << seed << "\n";
    // Export / Load User Files answer with a folder of the walk's own.
    static std::string files;
    files = dir + "user-files/";
    std::filesystem::create_directories(files);
    SDL_setenv_unsafe("GD09_DIALOG", files.c_str(), 1);
}

namespace {

// The handheld column of the defaults: the Steam Deck download
// (-DGD09_STEAM_DECK=ON, in enhancedProfile) and a launcher that sees a
// Deck (GD09_HANDHELD=1, module_entry.cpp). Saved settings still win.
bool handheldHost() {
    const char* h = SDL_getenv("GD09_HANDHELD");
    return h && h[0] == '1';
}

// Export User Files' names (gd01's GD01-user-*.json).
constexpr const char* kSettingsFile = "GD09-user-settings.json";
constexpr const char* kProgressFile = "GD09-user-progress.json";
// The Gamepad menu's Export / Import (gd01's GD01-controllers.json).
constexpr const char* kControllersFile = "GD09-controllers.json";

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
            if (j.type == Json::Type::Object && j["format"].str() == "gd09-enhanced") {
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
        if (j.type != Json::Type::Object || j["format"].str() != "gd09-enhanced") return "none";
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
    if (!hdrSurface_) {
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
    enhanced_.set("format", Json::string("gd09-enhanced"));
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
    // Development aid: GD09_DIALOG=<path> answers the dialog at once (the
    // walk tests); a folder answers the load dialogs with its exported file.
    if (const char* forced = SDL_getenv("GD09_DIALOG")) {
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
        static const SDL_DialogFileFilter kJson[] = {{"GD09 user files", "json"}};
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

// GD09-user-settings.json: every Enhanced Option (its value or default);
// GD09-user-progress.json: the career save (bands, progress, high scores).
void App::exportUserFiles(const std::string& dir) {
    std::string base = dir;
    if (!base.empty() && base.back() != '/' && base.back() != '\\') base += '/';
    Json all = Json::object();
    all.set("format", Json::string("gd09-enhanced"));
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
    // Rock Band's display gamma ramp: rnd (gamma 0.85) from config/default.dta,
    // set on the Xbox as the gamma ramp (pow(i / 256, gamma), RB 0x8246BD90),
    // which the XDK composes with its sRGB-to-TV conversion (RB 0x8253DFB8)
    // [C]: the device shows what the console sends an HDTV (render/device.h
    // setOutputGamma; D25). GD09_GAMMA overrides the exponent (0: none).
    {
        float gamma = 0.85f;
        if (const DataNode* rnd = ui_ && ui_->bootTree() ? ui_->bootTree()->find("rnd") : nullptr)
            if (const DataNode* g = rnd->find("gamma"); g && g->children.size() > 1) gamma = g->floatAt(1);
        if (const char* e = SDL_getenv("GD09_GAMMA")) gamma = float(std::atof(e));
        dev.setOutputGamma(gamma);
    }
    auto frameCap = [&] { return enhancedValue("max_fps") == "unlimited" ? 0 : std::clamp(std::atoi(enhancedValue("max_fps").c_str()), 30, 1000); };
    if (!SDL_getenv("GD09_FPS")) dev.setFrameCap(frameCap());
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
    // RecompLauncher's Big Picture mode (GD09_FULLSCREEN=1, module_entry.cpp):
    // Windowed counts as Full Screen (No Border) for this run; the saved
    // setting stays.
    if (const char* fs = SDL_getenv("GD09_FULLSCREEN"); fs && std::string(fs) == "1" && mode == "windowed") {
        if (screenModeApplied_ != "borderless") SDL_Log("gd09: full screen (RecompLauncher Big Picture): Windowed is not used this run");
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
        if (!SDL_getenv("GD09_FPS")) dev.setFrameCap(frameCap());  // the new mode's refresh rate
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
// when the counter is off. A chosen one that could not start shows as "<the one
// running> (<name> could not start)"; "none": no audio backend started.
void App::drawBackendLabel() {
    if (!ui_ || ui_->headless() || player_ || ui_->currentScreen() != "enhanced_options_screen") return;
    auto label = [](const std::string& id) -> std::string {
        static const std::map<std::string, std::string> k = {{"sdl3", "SDL3"},          {"vulkan", "Vulkan"}, {"opengl3", "OpenGL3"},
                                                             {"miniaudio", "miniaudio"}, {"openal", "OpenAL"}, {"faudio", "FAudio"}};
        auto it = k.find(id);
        return it == k.end() ? id : it->second;
    };
    auto shown = [&](const std::string& running, const std::string& chosen) {
        return label(running) + (chosen != running ? " (" + label(chosen) + " could not start)" : "");
    };
    std::string audio = startupBackends().audio;
    if (const char* b = SDL_getenv("GD09_AUDIO_BACKEND"); b && *b) audio = b;
    const std::string s = "Graphics: " + shown(graphicsBackendNow(), startupBackends().graphics) + "   Audio: " + shown(audioBackendNow(), audio);
    const float y = 650;  // above the help bar's legend (SELECT / BACK start at x 205): the counter's own line would run into it
    canvas_.flush();
    ui::ScreenText& t = ui_->screenText();
    t.begin(canvas_.renderer());
    t.draw(canvas_.renderer().materials(), "helveticablack.font", s, 25, y + 2, 18, {0, 0, 0, 0.6f}, 0x41);
    t.draw(canvas_.renderer().materials(), "helveticablack.font", s, 23, y, 18, {1, 1, 1, 0.9f}, 0x41);
}

// Bottom left, in GH2's menu font: the frames shown a second, counted over
// half a second as gd01's counter (D122). The old counter averaged each
// frame's 1 / dt (5 % a frame): with the world drawn at 24 a second (D55) the
// frames alternate long and short, and the mean of the rates is not the rate
// (2 ms + 10 ms frames: it read 300 for 167), a frame a few microseconds
// after the last jumped it by hundreds. GD09_FPSCOUNTER_LEGACY=1: the old
// average; GD09_FPSLOG=1 logs both against the frames counted.
void App::drawFpsCounter() {
    static const bool legacy = envOn("GD09_FPSCOUNTER_LEGACY"), log = envOn("GD09_FPSLOG");
    const uint64_t now = SDL_GetTicksNS();
    if (fpsLastNs_ && now > fpsLastNs_) {
        const double f = 1e9 / double(now - fpsLastNs_);
        fpsEma_ = fpsEma_ <= 0 ? f : fpsEma_ * 0.95 + f * 0.05;
    }
    fpsLastNs_ = now;
    ++fpsFrames_;
    if (!fpsWindowNs_) fpsWindowNs_ = now, fpsFrames_ = 0;
    else if (now - fpsWindowNs_ >= 500000000ull) {
        const double counted = double(fpsFrames_) * 1e9 / double(now - fpsWindowNs_);
        if (!legacy) fps_ = counted;
        if (log) SDL_Log("fps counter: shown %d, %d frames in %.0f ms = %.1f a second (the old average %.1f)", int(std::lround(legacy ? fpsEma_ : fps_)),
                         fpsFrames_, double(now - fpsWindowNs_) / 1e6, counted, fpsEma_);
        fpsWindowNs_ = now, fpsFrames_ = 0;
    }
    if (legacy) fps_ = fpsEma_;
    // Not in captures (GD09_SHOTS / GD09_WALK_SHOTS / GD09_SCREENSHOT_AT):
    // they are compared with the original's screens (card C17).
    static const bool capturing = SDL_getenv("GD09_SHOTS") || SDL_getenv("GD09_WALK_SHOTS") || SDL_getenv("GD09_SCREENSHOT_AT") || SDL_getenv("GD09_SCREENSHOT");
    if (!fpsCounter_ || !ui_ || ui_->headless() || capturing) return;
    char buf[32];
    std::snprintf(buf, sizeof buf, "%d FPS", int(std::lround(fps_)));
    canvas_.flush();
    ui::ScreenText& t = ui_->screenText();
    t.begin(canvas_.renderer());
    // The top-left corner: at the bottom it covered the help bar's BACK (C17).
    t.draw(canvas_.renderer().materials(), "helveticablack.font", buf, 25, 31, 22, {0, 0, 0, 0.6f}, 0x41);
    t.draw(canvas_.renderer().materials(), "helveticablack.font", buf, 23, 29, 22, {0.2f, 1, 0.3f, 1}, 0x41);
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
    std::string venue = venues::names()[1];
    // GD09_BACKDROP_VENUE=<name> (development aid): another venue's backdrop.
    if (const char* v = SDL_getenv("GD09_BACKDROP_VENUE"); v && *v) venue = v;
    auto b = std::make_unique<Backdrop>();
    for (const SongInfo& s : songs_)
        if (venues::forSong(*data_, s) == venue) {
            b->info = &s;
            break;
        }
    if (!b->info) b->info = &songs_.front();
    if (!loadVenue(venue, VenueVariant::Single)) return;
    world_->silent = true;  // silent and still: no crowd cheer at boot (GD09-023)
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
    // C30 (GAP-023): the backdrop's world runs worldbase.dta's game enter,
    // whose intro pick ends {gamecfg set coop_intro_category INTRO_VENUE}:
    // a port-only world, it must leave the game config as it found it, or
    // the first quickplay song took the venue intro instead of the INTRO
    // name-card shot the original shows (qp_solo's intro_category is
    // coop_intro_category on a first song) [C data: modes.dta, worldbase.dta].
    std::optional<Value> introCat;
    if (ui_)
        if (auto it = ui_->session().cfgSet.find("coop_intro_category"); it != ui_->session().cfgSet.end()) introCat = it->second;
    world_->start(false, false);
    world_->message("excitement", {Value::integer(3)});
    if (ui_) {
        if (introCat) ui_->session().cfgSet["coop_intro_category"] = *introCat;
        else ui_->session().cfgSet.erase("coop_intro_category");
    }
    // About 1.5 s of the song in fixed steps poses the band and frames the
    // shot; then nothing moves again (gd01's backdrop). A band that has not
    // shown its singer yet gets up to 5 s more: the backdrop must always
    // show the band (GD02-074).
    for (int i = 0; backdrop_ && (i < 45 || ((!backdrop_->framed || backdrop_->reaimMs >= 0) && i < 195)); ++i) updateBackdrop();
    if (!band_) SDL_Log("enhanced options: backdrop %s has no band", venue.c_str());
    else if (backdrop_ && !backdrop_->framed) SDL_Log("enhanced options: backdrop %s: no band shot", venue.c_str());
    if (const char* l = SDL_getenv("GD09_UILOG"); backdrop_ && l && *l && *l != '0') frameBackdropBand(BackdropCam::Measure);
    if (backdrop_) backdrop_->frozen = true, backdropWarm_ = !backdropShown_;
    if (const char* l = SDL_getenv("GD09_UILOG"); l && *l && *l != '0')
        SDL_Log("ui: menu backdrop loaded in %.1f ms", double(SDL_GetTicksNS() - t0) / 1e6);
}

// The backdrop's band is there, the shot picked, and the singer's head in
// the picture (the Enhanced walk's check).
bool App::menuBackdropFramed() {
    if (!backdrop_ || !backdrop_->framed || !band_ || !venueView_) return false;
    scene::Xfm head;
    if (!band_->objectXfm("singer", "bone_head.mesh", head)) return false;
    const gfx::Camera& cam = venueView_->camera();
    const gfx::Mat4 vp = cam.viewProj(false);
    float c[4];
    for (int r = 0; r < 4; ++r) c[r] = vp.at(r, 0) * head.pos[0] + vp.at(r, 1) * head.pos[1] + vp.at(r, 2) * head.pos[2] + vp.at(r, 3);
    return c[3] > 0 && std::fabs(c[0] / c[3]) < 1 && std::fabs(c[1] / c[3]) < 1;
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
        bool due = true;  // r68 H5-H6: as the song's (updateSong)
        const int pf = canvas_.renderer().post().peekWorldFrame(due);
        if (!chr::hairClockLegacy()) chr::setHairWorldFrame(pf, due);
        band_->update(world_->seconds(), world_->beats(), &cam);
        chr::clearHairWorldFrame();
    }
    // The shot (D31, GD09-053): one of the venue's own band shots, as RB's
    // picker has them (rbShots: NORMAL1111, the far shots of the whole band,
    // then directed_all), the one that shows most of the band's heads where
    // the Enhanced Options' boxes leave the picture free (the right half,
    // above the help box) [C: the shots and their playback; I: the choice].
    // It plays like a song's shot (its band targets' clips, the director),
    // then freezes with the band.
    if (!b.framed && band_ && director_ && b.simMs >= 500) {  // the band posed half a second first
        std::vector<scene::Xfm> heads;
        for (const auto& m : band_->members()) {
            scene::Xfm h;
            if (band_->objectXfm(m->slot, "bone_head.mesh", h) || band_->objectXfm(m->slot, "", h)) heads.push_back(h);
            if (SDL_getenv("GD09_UILOG")) SDL_Log("enhanced options: member %s at %.0f %.0f %.0f", m->slot.c_str(), h.pos[0], h.pos[1], h.pos[2]);
        }
        const scene::CamShot* best = nullptr;
        int bestScore = -1;
        for (const char* cat : {"NORMAL1111", "directed_all"}) {
            auto it = rbShots_.find(cat);
            if (it == rbShots_.end()) continue;
            for (const scene::CamShot* c : it->second) {
                const gfx::Camera cam = CameraDirector::evaluate(*world_, *c, 0);
                const gfx::Mat4 vp = cam.viewProj(false);
                int score = 0;
                for (const scene::Xfm& head : heads) {
                    float q[4];
                    for (int r = 0; r < 4; ++r) q[r] = vp.at(r, 0) * head.pos[0] + vp.at(r, 1) * head.pos[1] + vp.at(r, 2) * head.pos[2] + vp.at(r, 3);
                    if (q[3] <= 0) continue;
                    const float x = q[0] / q[3], y = q[1] / q[3];
                    if (x > -1 && x < 1 && y > -1 && y < 1) score += 1;          // in the picture
                    if (x > -0.05f && x < 0.95f && y > -0.2f && y < 0.9f) score += 2;  // beside the options' boxes
                }
                if (score > bestScore) best = c, bestScore = score;
            }
            if (bestScore >= int(heads.size()) * 3) break;
        }
        // D126: the band's own camera (frameBackdropBand), under the shot
        // nearest to it.
        static const bool camLegacy = envOn("GD09_BACKDROPCAM_LEGACY");
        if (!camLegacy)
            if (const scene::CamShot* near = frameBackdropBand()) best = near, b.reaimMs = b.simMs + 900;
        if (best) {
            forceBackdropShot(best);
            SDL_Log("enhanced options: backdrop on %s, shot %s (%s), score %d", b.info->id.c_str(), best->name.c_str(), best->category.c_str(), bestScore);
            b.framed = true;
        }
    }
    if (b.framed && b.reaimMs >= 0 && b.simMs >= b.reaimMs) b.reaimMs = -1, frameBackdropBand(BackdropCam::Reaim);
    if (b.framed && director_) {
        director_->update();
        if (b.fixedCam) venueView_->setCamera(b.cam);
        else if (director_->hasCamera()) venueView_->setCamera(director_->camera());
    }
    venueView_->update();
}

// The backdrop's shot, as a song's: its band targets' clips and places, then the director.
void App::forceBackdropShot(const scene::CamShot* shot) {
    if (const auto* bs = dynamic_cast<const scene::BandCamShot*>(shot)) {
        std::vector<std::pair<std::string, std::string>> groups;
        std::vector<std::pair<std::string, scene::Xfm>> moves;
        for (const auto& tg : bs->bandTargets) {
            if (!tg.anim.empty()) groups.emplace_back(tg.target, tg.anim);
            if (tg.teleport && !backdrop_->noTeleport) moves.emplace_back(tg.target, tg.to);
        }
        band_->rbShotTargets(groups, moves);
    }
    director_->forceShot(shot);
}

// The Enhanced Options backdrop's camera (D126, owner: "a shot that captures
// the singer, the drummer at the back and the guitar player at the right side
// of the singer", as gd01's): the singer in front, the drummer behind him, the
// guitarist to his right on the screen, in the picture's free right half (the
// boxes cover the left half; gd01 sets its singer at 0.75 / 0.3). RB has no
// such shot: its band shots frame the band across the whole picture
// (counted below with each shot's band targets' places; GD09_BACKDROP_SHOTS=1
// logs each one). So a fixed camera from the venue's places of the members,
// as gd01's drawMenuBackdrop. Returns the venue's band shot whose eye is
// nearest (its PostProc and its 3D crowd rows, the ones RB shows from
// there), forced without moving the band. GD09_BACKDROPCAM_LEGACY=1: the
// shot picked as before (D31), with its camera.
const scene::CamShot* App::frameBackdropBand(BackdropCam mode) {
    if (!backdrop_ || !band_ || !world_ || !director_) return nullptr;
    Backdrop& b = *backdrop_;
    auto member = [&](const char* part, const char* bone, gfx::Vec3& out) {
        for (const auto& m : band_->members())
            if (m->slot.find(part) != std::string::npos)
                if (scene::Xfm x; band_->objectXfm(m->slot, bone, x)) return out = {x.pos[0], x.pos[1], x.pos[2]}, true;
        return false;
    };
    gfx::Vec3 v, g, d, bs, feet, rg, rd, rb;
    const bool hasBass = member("bass", "bone_head.mesh", bs) && member("bass", "", rb);
    if (!member("vocals", "bone_head.mesh", v) || !member("guitar", "bone_head.mesh", g) || !member("drum", "bone_head.mesh", d) ||
        !member("vocals", "", feet) || !member("guitar", "", rg) || !member("drum", "", rd)) {
        SDL_Log("enhanced options: backdrop camera: singer, guitarist or drummer missing; the shot's camera");
        return nullptr;
    }
    const gfx::Vec3 v0 = v, g0 = g, d0 = d, bs0 = bs, feet0 = feet;
    // Where a shot's band targets put the members (its teleports move each
    // root; the head keeps its offset).
    auto placeFor = [&](const scene::CamShot* c) {
        v = v0, g = g0, d = d0, bs = bs0, feet = feet0;
        if (const auto* bc = dynamic_cast<const scene::BandCamShot*>(c))
            for (const auto& tg : bc->bandTargets) {
                if (!tg.teleport) continue;
                const gfx::Vec3 to{tg.to.pos[0], tg.to.pos[1], tg.to.pos[2]};
                if (tg.target.find("vocals") != std::string::npos) v = v0 + (to - feet0), feet = to;
                else if (tg.target.find("guitar") != std::string::npos) g = g0 + (to - rg);
                else if (tg.target.find("drum") != std::string::npos) d = d0 + (to - rd);
                else if (tg.target.find("bass") != std::string::npos && hasBass) bs = bs0 + (to - rb);
            }
    };
    auto at = [](const gfx::Camera& cam, gfx::Vec3 p, float& x, float& y) {
        const gfx::Mat4 vp = cam.viewProj(false);
        float q[4];
        for (int r = 0; r < 4; ++r) q[r] = vp.at(r, 0) * p.x + vp.at(r, 1) * p.y + vp.at(r, 2) * p.z + vp.at(r, 3);
        if (q[3] <= 0) return false;
        x = (q[0] / q[3] + 1) * 0.5f, y = (1 - q[1] / q[3]) * 0.5f;
        return true;
    };
    // The composition: the three heads in x 0.53..0.95 (clear of the boxes'
    // edge at 0.5), y 0.04..0.62, the guitarist right of the singer, the
    // drummer from the singer to the guitarist, the singer head to feet over
    // 0.2 of the height (gd01 0.37; RB's arenas are wide), the bassist not in
    // the right half.
    auto fits = [&](const gfx::Camera& cam) {
        float xv, yv, xg, yg, xd, yd, xf, yf, xb = 0, yb = 0;
        if (!at(cam, v, xv, yv) || !at(cam, g, xg, yg) || !at(cam, d, xd, yd) || !at(cam, feet, xf, yf)) return false;
        for (auto [x, y] : {std::pair{xv, yv}, {xg, yg}, {xd, yd}})
            if (x < 0.53f || x > 0.95f || y < 0.04f || y > 0.62f) return false;
        if (hasBass && at(cam, bs, xb, yb) && xb > 0.5f && xb < 1 && yb > 0 && yb < 1) return false;
        return yf - yv > 0.2f && xg > xv + 0.08f && xd > xv - 0.02f && xd < xg + 0.02f;
    };
    const bool shotLog = envOn("GD09_BACKDROP_SHOTS");
    int shots = 0, fitting = 0;
    for (const auto& [cat, list] : rbShots_)
        for (const scene::CamShot* c : list) {
            const gfx::Camera cam = CameraDirector::evaluate(*world_, *c, 0);
            placeFor(c);
            ++shots, fitting += fits(cam);
            if (shotLog) {
                const gfx::Vec3 e = cam.position();
                float xv = -9, yv = -9, xg = -9, yg = -9, xd = -9, yd = -9;
                at(cam, v, xv, yv), at(cam, g, xg, yg), at(cam, d, xd, yd);
                SDL_Log("backdrop shot %s %s eye %.0f %.0f %.0f singer %.2f %.2f guitarist %.2f %.2f drummer %.2f %.2f%s", cat.c_str(), c->name.c_str(), e.x,
                        e.y, e.z, xv, yv, xg, yg, xd, yd, fits(cam) ? " fits" : "");
            }
        }
    placeFor(nullptr);
    // The audience as upright capsules (a placement is its card's middle,
    // the feet half the card's height below, CrowdView's 3D placement; raised
    // hands reach 90 over the feet): a sight line from the eye to a head or
    // the singer's shoulders passing within 22 of one (arms out) is blocked
    // (gd01's crowd covers its singer's legs too).
    struct Body {
        gfx::Vec3 mid;
        float h;
    };
    std::vector<Body> crowd;
    for (const Crowd::State& st : world_->crowd().crowds())
        for (const Crowd::Archetype& a : st.archetypes)
            for (const scene::Xfm& p : a.placements) crowd.push_back({{p.pos[0], p.pos[1], p.pos[2]}, a.height});
    auto blocked = [&](gfx::Vec3 eye) {
        int n = 0;
        const gfx::Vec3 chest = v * 0.75f + feet * 0.25f;  // the shoulders
        for (gfx::Vec3 p : {v, chest, g, d}) {
            bool hit = false;
            for (const Body& c : crowd) {
                const float z0 = c.mid.z - c.h * 0.5f, z1 = z0 + 90;  // feet, raised hands
                // The closest point of the sight line to the capsule's axis, in the ground plane.
                const gfx::Vec3 dir = p - eye;
                const float dd = dir.x * dir.x + dir.y * dir.y;
                if (dd < 1e-6f) continue;
                const float t = std::clamp(((c.mid.x - eye.x) * dir.x + (c.mid.y - eye.y) * dir.y) / dd, 0.0f, 0.97f);
                const gfx::Vec3 q = eye + dir * t;
                if (std::hypot(q.x - c.mid.x, q.y - c.mid.y) < 22 && q.z > z0 && q.z < z1) hit = true;
            }
            n += hit;
        }
        return n;
    };
    // The check (GD09_UILOG, after the backdrop froze, either way): the picture's composition.
    if (mode == BackdropCam::Measure) {
        const gfx::Camera& cam = venueView_->camera();
        float x[5] = {-1, -1, -1, -1, -1}, y[5] = {-1, -1, -1, -1, -1};
        at(cam, v, x[0], y[0]), at(cam, g, x[1], y[1]), at(cam, d, x[2], y[2]), at(cam, bs, x[3], y[3]), at(cam, feet, x[4], y[4]);
        SDL_Log("enhanced options: backdrop composition %s, sight lines blocked by the crowd %d of 4; heads singer %.2f %.2f guitarist %.2f %.2f "
                "drummer %.2f %.2f bassist %.2f %.2f, singer's feet %.2f %.2f",
                fits(cam) ? "ok" : "FAIL", blocked(cam.position()), x[0], y[0], x[1], y[1], x[2], y[2], x[3], y[3], x[4], y[4]);
        return nullptr;
    }
    // The RB shots' eyes: where Harmonix put cameras (inside the venue, clear of its walls).
    std::vector<gfx::Vec3> rbEyes;
    for (const auto& [cat, list] : rbShots_)
        for (const scene::CamShot* c : list) rbEyes.push_back(CameraDirector::evaluate(*world_, *c, 0).position());
    // The camera: turned so a point beside the singer sits at the focus point
    // (0.76 / 0.3; gd01 shifts its projection there), its field of view
    // making the singer 0.4 of the picture's height (gd01's 0.37), widened
    // until the composition fits. The stage's axes from the band (back:
    // singer to drummer, right: toward the guitarist); distances grow with
    // the band's spacing past small_club_01's (singer-guitarist 80).
    std::array<float, 9> k{30, -260, 80, 38, 32, -6, 0.76f, 0.3f, 0};
    // GD09_BACKDROP_CAM="eye_right eye_back eye_up target_right target_back target_up focus_x focus_y y_fov" (development aid; y_fov 0: fitted).
    const char* devCam = SDL_getenv("GD09_BACKDROP_CAM");
    if (devCam) std::sscanf(devCam, "%f %f %f %f %f %f %f %f %f", &k[0], &k[1], &k[2], &k[3], &k[4], &k[5], &k[6], &k[7], &k[8]);
    const gfx::Vec3 up{0, 0, 1};
    gfx::Vec3 back, right, target;
    float sc = 1;
    auto axes = [&] {
        back = normalize(gfx::Vec3{d.x - v.x, d.y - v.y, 0});
        right = {back.y, -back.x, 0};
        if (dot(g - v, right) < 0) right = right * -1.0f;
        sc = std::clamp(std::hypot(g.x - v.x, g.y - v.y) / 80.6f, 1.0f, 3.0f);
        target = v + (right * k[3] + back * k[4] + up * k[5]) * sc;
    };
    auto build = [&](gfx::Vec3 eye, float fov) {
        const float t = std::tan(fov * 0.5f), sx = (k[6] * 2 - 1) * t * (16.0f / 9.0f), sz = (1 - k[7] * 2) * t;
        const gfx::Vec3 f = normalize(target - eye);
        const float yaw = std::atan2(f.x, f.y) - std::atan(sx / std::hypot(1.0f, sz)), pitch = std::atan2(f.z, std::hypot(f.x, f.y)) - std::atan(sz);
        gfx::Camera c = gfx::Camera::lookAt(eye, eye + gfx::Vec3{std::sin(yaw) * std::cos(pitch), std::cos(yaw) * std::cos(pitch), std::sin(pitch)});
        c.yFov = fov, c.nearPlane = 5, c.farPlane = 10000;
        return c;
    };
    auto fitted = [&](gfx::Vec3 eye) {
        const float dist = std::sqrt(dot(v - eye, v - eye));
        float fov = k[8] > 0 ? k[8] : std::min(1.0f, 2 * std::atan((v.z - feet.z) / (2 * 0.4f * std::max(dist, 1.0f))));
        gfx::Camera c = build(eye, fov);
        for (; k[8] <= 0 && !fits(c) && fov < 1.2f; fov += 0.05f) c = build(eye, fov);
        return c;
    };
    // The band where it stands, or where one of RB's whole-band shots
    // (NORMAL1111, directed_all: none of the band hidden) puts it; for each,
    // gd01's eye (215 in front, 32 over the mouth, beside him) and others
    // back and up from there, each within 250 of one of RB's camera places;
    // the camera that fits with the fewest blocked sight lines, then the
    // nearest to gd01's.
    std::vector<const scene::CamShot*> places{nullptr};
    for (const auto& [cat, list] : rbShots_)
        if (cat == "NORMAL1111" || cat == "directed_all")
            for (const scene::CamShot* c : list)
                if (dynamic_cast<const scene::BandCamShot*>(c)) places.push_back(c);
    placeFor(nullptr);
    axes();
    gfx::Vec3 eye = mode == BackdropCam::Reaim ? b.cam.position() : v + (right * k[0] + back * k[1]) * sc + up * k[2];
    gfx::Camera cam = fitted(eye);
    int eyeBlocked = blocked(eye), tried = 0;
    const scene::CamShot* placedBy = nullptr;
    if (mode == BackdropCam::Reaim) {
        b.cam = cam;
        SDL_Log("enhanced options: backdrop camera: aimed again at the posed band, field of view %.2f, composition %s", double(cam.yFov), fits(cam) ? "ok" : "FAIL");
        return nullptr;
    }
    if (!devCam) {
        float bestCost = 1e30f;
        for (const scene::CamShot* pl : places) {
            placeFor(pl);
            axes();
            for (float bk : {215.0f, 260.0f, 320.0f, 400.0f, 500.0f, 650.0f})
                for (float upz : {32.0f, 60.0f, 90.0f, 130.0f, 170.0f})
                    for (float rt : {-30.0f, 0.0f, 30.0f, 60.0f}) {
                        const gfx::Vec3 e = v + (right * rt - back * bk) * sc + up * upz;
                        float nearRb = 1e30f;
                        for (const gfx::Vec3& r : rbEyes) nearRb = std::min(nearRb, std::sqrt(dot(r - e, r - e)));
                        if (nearRb > 250 * sc) continue;
                        const gfx::Camera c = fitted(e);
                        ++tried;
                        if (!fits(c)) continue;
                        const int bl = blocked(e);
                        // Low eyes first: the lighting rigs hang above.
                        const float cost = float(bl) * 1000 + std::fabs(bk - 215) * 0.5f + std::fabs(upz - 32) * 2 + std::fabs(rt - 30) * 0.5f;
                        if (cost < bestCost) bestCost = cost, eye = e, cam = c, eyeBlocked = bl, placedBy = pl;
                    }
        }
        placeFor(placedBy);
    }
    // Under the chosen places' shot (its band targets, PostProc and 3D crowd
    // rows); the band where it stands: the whole-band shot whose eye is
    // nearest, the band left in place.
    const scene::CamShot* under = placedBy;
    if (!under) {
        float nearDist = 1e30f;
        for (const scene::CamShot* c : places)
            if (c) {
                const gfx::Vec3 e = CameraDirector::evaluate(*world_, *c, 0).position() - eye;
                if (dot(e, e) < nearDist) under = c, nearDist = dot(e, e);
            }
    }
    b.fixedCam = true, b.cam = cam, b.focus = std::sqrt(dot(v - eye, v - eye)), b.noTeleport = !placedBy;
    SDL_Log("enhanced options: backdrop camera: %d of the venue's %d shots frame it; fixed, eye %.0f %.0f %.0f (of %d places), field of view %.2f, "
            "band placed by %s, under %s; composition %s, sight lines blocked by the crowd %d of 4",
            fitting, shots, eye.x, eye.y, eye.z, tried, double(cam.yFov), placedBy ? placedBy->name.c_str() : "the venue", under ? under->name.c_str() : "-",
            fits(cam) ? "ok" : "FAIL", eyeBlocked);
    if (const char* l = SDL_getenv("GD09_UILOG"); l && *l && *l != '0')
        for (auto [n, p] : {std::pair{"singer", v}, {"guitarist", g}, {"drummer", d}, {"bassist", bs}}) {
            float x = -1, y = -1;
            if (std::string(n) != "bassist" || hasBass) at(cam, p, x, y);
            SDL_Log("enhanced options: backdrop %s head at %.2f %.2f of the picture (%.0f %.0f %.0f)", n, double(x), double(y), p.x, p.y, p.z);
        }
    return under;
}

// One frame of the song screen without the menus (--song, the debug list):
// GH2's track and HUD (or the debug highway), then the 2D text on top.
// GD09_PERF=1 (to measure on the Mac): per frame on average over the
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
        // Development aid: GD09_TRACK=0 hides the track (to look at the band).
        const char* showTrack = SDL_getenv("GD09_TRACK");
        if (!showTrack || *showTrack != '0') {
            track_->draw(canvas_.renderer(), *sceneCache_, *song_, *player_, t + float(videoOffsetMs_), speed);
            if (track2_ && player2_) track2_->draw(canvas_.renderer(), *sceneCache_, *song_, *player2_, t + float(videoOffsetMs_), speed);
            updateTouchLanes();
        }
        // Development aid: GD09_HUD=0 hides the HUD (to look at the track).
        const char* showHud = SDL_getenv("GD09_HUD");
        std::vector<PerformerState> players{player_->state()};
        if (player2_) players.push_back(player2_->state());
        const PerformerState band = coopBand_ ? coopBand_->state() : PerformerState{};
        if (!showHud || *showHud != '0') hud_->draw(canvas_.renderer(), *sceneCache_, canvas_, players, coopBand_ ? &band : nullptr, t);
        // Development aid: GD09_STATS=1 prints the frame rate and particles.
        if (SDL_getenv("GD09_STATS")) {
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
    } else if ((vocal_ || rbTrack_) && sceneCache_) {
        drawWorld();
        // gd09 C9 (r6 7.1): nothing of the world sorts over the track: the
        // depth is cleared after the world, as drawTrack does under the
        // menus (the vocal mic drew through the highway in --song runs).
        // GD09_TRACKDEPTH_LEGACY=1: not cleared.
        static const bool trackDepthLegacy = SDL_getenv("GD09_TRACKDEPTH_LEGACY") != nullptr;
        if (!trackDepthLegacy) {
            canvas_.flush();
            canvas_.renderer().device().clear(nullptr, true);
        }
        drawRbTracks(t, speed);
        if (seats_.empty() && !rbHud_) highway_.drawHud(canvas_, *player_, title);
    } else {
        highway_.draw(canvas_, *song_, *player_, t, speed, title, flashes_);
        char buf[64];
        std::snprintf(buf, sizeof buf, "%d:%02d / %d:%02d", int(std::max(0.0f, t) / 60000), int(std::max(0.0f, t) / 1000) % 60,
                      int(song_->endMs / 60000), int(song_->endMs / 1000) % 60);
        canvas_.text(24, 44, 1.5f, {160, 160, 170, 255}, buf);
    }
    // GH2's HUD shows "SONG FAILED!" itself (HudView).
    if (songLost() && !gh2 && !rbHud_) canvas_.textCentered(kScreenW * 0.5f, 330, 4, {230, 60, 60, 255}, "SONG FAILED");
    else if (paused_) canvas_.textCentered(kScreenW * 0.5f, 330, 4, {235, 235, 240, 255}, "PAUSED");
    if (captureDebugScreenshot(canvas_, true, t)) running_ = false;
    canvas_.end();
}

// The first screen, shown until there is a disc image. All its drawing is
// here, in one place, for the renderer that replaces the debug canvas.
void App::startCapture() {
    capture_ = true;
    std::string dir = input_.reportPath();
    dir = dir.substr(0, dir.find_last_of("/\\") + 1);
    captureFile_ = dir + "input-capture.txt";
    captureOut_.open(captureFile_);
    captureOut_ << app::kProgram << " " << app::kVersion << " input capture (send this file with a bug report)\n";
    int v = SDL_GetVersion();
    captureOut_ << "SDL " << SDL_VERSIONNUM_MAJOR(v) << "." << SDL_VERSIONNUM_MINOR(v) << "." << SDL_VERSIONNUM_MICRO(v) << ", video "
                << (SDL_GetCurrentVideoDriver() ? SDL_GetCurrentVideoDriver() : "?") << "\n"
                << "Each line: a raw event (the device's own numbers), the gamepad button SDL maps it to, then what a\n"
                << "one-player song does with it (-> action) or why it is ignored.\n\n";
    input_.setTraceSink([this](const std::string& l) {
        captureOut_ << l << "\n";
        captureOut_.flush();
        captureTail_.push_back(l);
        if (captureTail_.size() > 16) captureTail_.erase(captureTail_.begin());
    });
    SDL_Log("input capture: %s", captureFile_.c_str());
}

void App::frameCapture() {
    input_.drainKernel();  // the report's kernel line (GD09-061)
    const SDL_Color text{235, 235, 240, 255}, dim{150, 150, 165, 255}, accent{255, 210, 80, 255};
    canvas_.begin({14, 12, 20, 255});
    canvas_.textCentered(kScreenW * 0.5f, 40, 3, text, "Input capture");
    canvas_.textCentered(kScreenW * 0.5f, 85, 1.8f, accent, "Strum down 5 times, strum up 5 times, press each fret (green to orange),");
    canvas_.textCentered(kScreenW * 0.5f, 110, 1.8f, accent, "move the whammy bar, tilt the guitar up, press Start. Then Esc.");
    std::string devs;
    for (const Input::Device& d : input_.devices())
        if (d.id != "touch") devs += (devs.empty() ? "" : "   ") + d.name + " (" + (d.player < 0 ? "no player" : "player " + std::to_string(d.player + 1)) + ")";
    canvas_.textCentered(kScreenW * 0.5f, 145, 1.4f, dim, devs);
    char c[160];
    std::snprintf(c, sizeof c, "strums %d   frets %d %d %d %d %d   whammy %d   Overdrive %d", captureCounts_[0], captureCounts_[1], captureCounts_[2],
                  captureCounts_[3], captureCounts_[4], captureCounts_[5], captureCounts_[6], captureCounts_[7]);
    canvas_.textCentered(kScreenW * 0.5f, 180, 2, text, c);
    float y = 230;
    for (const std::string& l : captureTail_) canvas_.text(60, y, 1.3f, dim, l), y += 26;
    canvas_.textCentered(kScreenW * 0.5f, 690, 1.3f, dim, "Saved to " + captureFile_);
    if (captureDebugScreenshot(canvas_, false, 0)) running_ = false;
    canvas_.end();
}

void App::frameNeedData() {
    if (SDL_getenv("GD09_DIALOG") && !picker_.busy() && dataMessage_.empty()) picker_.open(window_);  // headless tests
    const SDL_Color text{235, 235, 240, 255}, dim{150, 150, 165, 255}, accent{255, 210, 80, 255}, bad{240, 90, 80, 255};
    canvas_.begin({14, 12, 20, 255});
    canvas_.textCentered(kScreenW * 0.5f, 150, 4, text, app::kWindowTitle);
    canvas_.textCentered(kScreenW * 0.5f, 200, 2, dim, std::string(app::kProgram) + " " + app::kVersion +
                                                         ": The Beatles: Rock Band (Xbox 360) reimplementation");
    canvas_.fillRect(190, 280, 900, 150, {40, 34, 60, 255});
#ifdef __ANDROID__
    canvas_.textCentered(kScreenW * 0.5f, 310, 2.5f, accent, "Tap the screen to choose your");
#else
    canvas_.textCentered(kScreenW * 0.5f, 310, 2.5f, accent, "Click or press Enter to choose your");
#endif
    canvas_.textCentered(kScreenW * 0.5f, 345, 2.5f, accent, "Rock Band (Xbox 360) disc image (.iso)");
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

// The debug song list (GD09_DEBUG_MENU=1, or when GH2's menus cannot start).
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
