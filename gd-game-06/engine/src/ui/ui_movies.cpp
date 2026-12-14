// SPDX-License-Identifier: LicenseRef-GDE-PolyForm-NC-1.0.0-plus-terms
// Guitar Dream Engine, https://github.com/mbracali/prj-gd-engine. See LICENSE and LICENSE-ADDITIONAL-TERMS.md.
// GH3's texture-slot movies: videos the screen elements draw while the game
// goes on (the loading screen's loading_flying, the win / loss videos, the
// end credits), unlike PlayMovie's modal boot movies (textureslot 0, played
// by the app, ui/natives_game.cpp).
#include <SDL3/SDL_log.h>

#include <string>

#include "audio/mixer.h"
#include "data/qbkey.h"
#include "script/vm.h"
#include "ui/ui_movies.h"

namespace ui {

namespace {

uint32_t K(const char* s) { return qbkey::key(s); }

int slotOf(const qb::Struct& p) { return int(qs::Vm::number(qs::Vm::param(p, K("textureslot")), 1)); }

}  // namespace

gfx::TextureId UiSystem::movieTexture(uint32_t key) const {
    for (const auto& [n, s] : movies_)
        if (s->el.texture == key) return s->tex;
    return {};
}

std::string UiSystem::movieInSlot0() const { return movieInSlot(0); }

std::string UiSystem::movieInSlot(int slot) const {
    auto it = movies_.find(slot);
    return it != movies_.end() && it->second->started ? it->second->name : std::string();
}

namespace {

// Played to its stated length: every picture shown and the last one's time over.
bool pictureEnded(UiSystem::MovieSlot& s) {
    if (!s.player->streamEnded()) return false;
    const double end = s.player->endMs();
    return end < 0 || s.ms >= end - 1e-6;
}

// After the boot's `intro` (boot.md 3.1): its last picture, then pure black
// for 72 frames (1.20 s at 60 a second) before the title screen. The
// scripts' own 2 frames after the movie (PlayMovieAndWait) are part of it,
// so the movie counts as playing for the other 70 (by game time), nothing
// drawn; its sound fades out over the first 0.39 s, then silence.
// [UNKNOWN in boot.md: what the game does during the black; here the
// movie's end is held, the scripts' order unchanged.]
constexpr double kIntroBlackMs = (72 - 2) * 1000.0 / 60.0;
constexpr float kIntroSoundFadeS = 0.39f;

bool ended(UiSystem::MovieSlot& s) {
    if (!pictureEnded(s)) return false;
    return !s.tail || s.ms >= s.tailUntilMs - 1e-6;
}

void logMovieEnd(const UiSystem::MovieSlot& s, const char* how, const qs::Vm& vm) {
    if (!s.boot) return;
    SDL_Log("movie %s: %s at frame %llu (game %.3f s, real %.3f s); pictures on frames %llu..%llu", s.name.c_str(), how,
            (unsigned long long)vm.frame(), vm.clockMs() / 1000.0, qs::Vm::realMs() / 1000.0, (unsigned long long)s.firstPictureFrame,
            (unsigned long long)s.lastPictureFrame);
}

}  // namespace

void UiSystem::advanceMovies(double dtMs) {
    // Their clocks: game time (the frames' delta times; the sound plays
    // along), before the scripts' pass, so PlayMovieAndWait sees a movie
    // ended in the frame its stated length is over. OPEN: whether the
    // console paces Bink pictures by their sound.
    for (auto& [n, sp] : movies_) {
        MovieSlot& s = *sp;
        if (s.started && !s.paused) s.ms += dtMs;
        if (s.started && s.boot && !s.tail && s.name == "intro" && pictureEnded(s)) {
            s.tail = true, s.tailUntilMs = s.ms + kIntroBlackMs;
            if (movieMixer && s.player->hasSound()) movieMixer->fadeOut(kIntroSoundFadeS);
            SDL_Log("movie %s: last picture over at frame %llu (game %.3f s): black for %.0f ms, its sound faded over %.2f s", s.name.c_str(),
                    (unsigned long long)vm_.frame(), vm_.clockMs() / 1000.0, kIntroBlackMs, double(kIntroSoundFadeS));
        }
    }
}

void UiSystem::updateMovies(double) {
    for (auto it = movies_.begin(); it != movies_.end();) {
        MovieSlot& s = *it->second;
        // no_hold: gone at its end, its stated length (the last picture
        // shown for its time); else its last picture stays [I: the names].
        if (s.started && !s.loop && !s.hold && ended(s)) {
            logMovieEnd(s, "ended", vm_);
            if (it->first == 0) lastMovieName_ = s.name, lastMoviePictureFrame_ = s.lastPictureFrame;
            it = movies_.erase(it);
        } else {
            ++it;
        }
    }
}

void UiSystem::moviesToDraw(std::vector<const Element*>& out) {
    for (auto& [n, sp] : movies_) {
        MovieSlot& s = *sp;
        if (!s.started || s.tail) continue;  // the intro's black (boot.md 3.1)
        int w = 0, h = 0;
        if (s.player->takeFrame(s.ms, s.rgba, w, h)) {
            if (!s.tex || w != s.w || h != s.h) {
                if (s.tex) dev_.destroyTexture(s.tex);
                std::string error;
                const gfx::TexLevel level{s.rgba.data(), s.rgba.size()};
                s.tex = dev_.createTexture({w, h, 1, gfx::TexFormat::RGBA8, gfx::TexKind::Tex2D}, &level, error);
                if (!s.tex) SDL_Log("movie %s: %s", s.name.c_str(), error.c_str());
                s.w = w, s.h = h;
                // Fitted to the 1280 x 720 screen (a few videos are 1280 x 780) [I].
                s.el.w = float(w), s.el.h = float(h), s.el.sx = 1280.0f / float(w), s.el.sy = 720.0f / float(h);
            } else {
                dev_.updateTexture(s.tex, s.rgba.data(), size_t(w) * 4);
            }
        }
        if (!s.tex) continue;
        s.rendered = true;
        if (s.boot) {
            if (!s.firstPictureFrame) {
                s.firstPictureFrame = vm_.frame();
                SDL_Log("movie %s: first picture at frame %llu%s", s.name.c_str(), (unsigned long long)s.firstPictureFrame,
                        n == 0 && !lastMovieName_.empty()
                            ? (", " + std::to_string(s.firstPictureFrame - lastMoviePictureFrame_ - 1) + " frames without a movie after " + lastMovieName_ + "'s last picture").c_str()
                            : "");
            }
            s.lastPictureFrame = vm_.frame();
        }
        out.push_back(&s.el);
    }
}

void UiSystem::addMovieNatives() {
    using qs::ScriptRun;
    using qs::Vm;
    // A slot's movie, opened (not started): its z is texturepri; looping
    // unless no_looping / no_loop; held at its end unless no_hold [I: the
    // flags' names; C scripts].
    auto open = [this](const std::string& name, int slot, const qb::Struct& p) -> MovieSlot* {
        auto s = std::make_unique<MovieSlot>();
        s->dev = &dev_;
        s->name = name;
        s->player = std::make_unique<MoviePlayer>();
        std::string error;
        if (!MoviePlayer::available() || !s->player->open(disc_, "DATA/MOVIES/BIK/" + name + ".bik.xen", error)) {
            if (!error.empty()) SDL_Log("movie %s: %s", name.c_str(), error.c_str());
            movies_.erase(slot);
            return nullptr;
        }
        s->loop = !Vm::flag(p, K("no_looping")) && !Vm::flag(p, K("no_loop"));
        s->hold = !Vm::flag(p, K("no_hold"));
        s->el.type = K("spriteelement");
        s->el.texture = K(("movie_slot_" + std::to_string(slot)).c_str());
        s->el.justX = s->el.justY = -1;
        s->el.z = Vm::number(Vm::param(p, K("texturepri")), 0), s->el.zGiven = true;
        MovieSlot* raw = s.get();
        movies_[slot] = std::move(s);
        return raw;
    };
    auto name = [](const qb::Value* v) {
        std::string n = v ? v->str : std::string();
        // 'movies\bik\loading_flying.bik.xen' -> loading_flying
        if (const size_t b = n.find_last_of("\\/"); b != std::string::npos) n = n.substr(b + 1);
        if (const size_t d = n.find('.'); d != std::string::npos) n = n.substr(0, d);
        return n;
    };
    vm_.addNative("LoadMovieIntoBuffer", [this, name](Vm&, ScriptRun&, qb::Struct& p) {
        movieBuffers_[int(Vm::number(Vm::param(p, K("buffer_slot")), 0))] = name(Vm::param(p, K("movie")));
        return true;
    });
    // PlayMovieFromBuffer {buffer_slot textureslot texturepri [no_hold]
    // [wait_until_rendered]}: plays the buffer's movie; wait_until_rendered
    // holds the script until its first picture is on the screen (the
    // loading screen is up before the song loads) [C create_loading_screen].
    vm_.addNative("PlayMovieFromBuffer", [this, open](Vm&, ScriptRun& run, qb::Struct& p) {
        auto b = movieBuffers_.find(int(Vm::number(Vm::param(p, K("buffer_slot")), 0)));
        if (b == movieBuffers_.end()) return false;
        const int slot = slotOf(p);
        MovieSlot* s = open(b->second, slot, p);
        if (!s || !s->player->startStream(s->loop)) return false;
        s->started = true;
        if (Vm::flag(p, K("wait_until_rendered"))) {
            run.waitFor = [this, slot] {
                auto it = movies_.find(slot);
                return it == movies_.end() || it->second->rendered;
            };
        }
        return true;
    });
    vm_.addNative("PreLoadMovie", [this, open](Vm&, ScriptRun&, qb::Struct& p) {
        const qb::Value* m = Vm::param(p, K("movie"));
        if (m) slotMovieEvents.push_back("preload " + m->str);
        return m && open(m->str, slotOf(p), p) != nullptr;
    });
    vm_.addNative("IsMoviePreLoaded", [this](Vm&, ScriptRun&, qb::Struct& p) { return movies_.count(slotOf(p)) != 0; });
    vm_.addNative("StartPreLoadedMovie", [this](Vm&, ScriptRun&, qb::Struct& p) {
        auto it = movies_.find(slotOf(p));
        if (it == movies_.end() || it->second->started) return false;
        it->second->started = it->second->player->startStream(it->second->loop);
        slotMovieEvents.push_back((it->second->started ? "start " : "start failed ") + it->second->name);
        return it->second->started;
    });
    // PlayMovie {textureslot texturepri no_looping no_hold [noblack] movie}
    // (PlayMovieAndWait: the boot's four movies, the bonus and tier videos,
    // create_main_menu's intro with noblack): played in its texture slot at
    // texturepri, the scripts going on, so PlayMovieAndWait's own loop does
    // the rest: the black under it (fadetoblack), the 2 frames after, the
    // skip (START or A after a frame without one; Back does not), and
    // IsMoviePlaying (boot.md 3.1). With its sound (the mixer, its clock),
    // but for noblack's (GH3_Intro: the hands flipping the card, no sound
    // [I]). Its first picture is decoded before PlayMovie returns, so it is
    // on the screen the frame it starts [I].
    vm_.addNative("PlayMovie", [this, open](Vm&, ScriptRun&, qb::Struct& p) {
        const qb::Value* m = Vm::param(p, K("movie"));
        if (!m) return false;
        // Enhanced > Skip Intro: the boot's movies are not played;
        // PlayMovieAndWait sees no movie playing and goes on.
        if (skipMovie && skipMovie(m->str)) {
            SDL_Log("skip intro: movie %s skipped", m->str.c_str());
            skippedMovies.push_back(m->str);
            return true;
        }
        if ((moviePlays && !moviePlays(m->str)) || !MoviePlayer::available()) {
            SDL_Log("movie %s: not played (%s)", m->str.c_str(), MoviePlayer::available() ? "walk / development switch" : "no video support");
            return true;
        }
        const int slot = int(Vm::number(Vm::param(p, K("textureslot")), 0));
        const bool noblack = Vm::flag(p, K("noblack"));
        MovieSlot* s = open(m->str, slot, p);
        if (!s || !s->player->startStream(s->loop, noblack ? nullptr : movieMixer)) {
            movies_.erase(slot);
            return true;
        }
        s->started = true;
        s->boot = !noblack;
        s->startFrame = vm_.frame();
        if (s->boot) startedMovies.push_back(m->str);
        s->player->waitFirstPicture(2000);
        if (s->boot)
            SDL_Log("movie %s: start at frame %llu (game %.3f s, real %.3f s)%s", m->str.c_str(), (unsigned long long)s->startFrame,
                    vm_.clockMs() / 1000.0, Vm::realMs() / 1000.0, s->player->hasSound() ? ", with its sound" : "");
        return true;
    });
    vm_.addNative("IsMoviePlaying", [this](Vm&, ScriptRun&, qb::Struct& p) {
        auto it = movies_.find(slotOf(p));
        return it != movies_.end() && it->second->started && (it->second->loop || !ended(*it->second));
    });
    vm_.addNative("KillMovie", [this](Vm&, ScriptRun&, qb::Struct& p) {
        const int slot = slotOf(p);
        if (auto it = movies_.find(slot); it != movies_.end()) {
            logMovieEnd(*it->second, "killed", vm_);
            if (slot == 0) lastMovieName_ = it->second->name, lastMoviePictureFrame_ = it->second->lastPictureFrame;
            movies_.erase(it);
        }
        return true;
    });
    vm_.addNative("KillAllMovies", [this](Vm&, ScriptRun&, qb::Struct&) {  // every slot (GuitarEvent_SongWon_Spawned)
        for (auto& [slot, m] : movies_) {
            logMovieEnd(*m, "killed", vm_);
            if (slot == 0) lastMovieName_ = m->name, lastMoviePictureFrame_ = m->lastPictureFrame;
        }
        movies_.clear();
        return true;
    });
    for (const char* n : {"PauseMovie", "ResumeMovie"}) {
        const bool pause = std::string(n) == "PauseMovie";
        vm_.addNative(n, [this, pause](Vm&, ScriptRun&, qb::Struct& p) {
            auto it = movies_.find(slotOf(p));
            if (it == movies_.end()) return false;
            it->second->paused = pause;
            return true;
        });
    }
}

}  // namespace ui
