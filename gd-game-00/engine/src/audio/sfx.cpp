// SPDX-License-Identifier: LicenseRef-GDE-PolyForm-NC-1.0.0-plus-terms
// Guitar Dream Engine, https://github.com/mbracali/prj-gd-engine. See LICENSE and LICENSE-ADDITIONAL-TERMS.md.
#include "audio/sfx.h"

#include <SDL3/SDL.h>

#include <array>
#include <vector>

#include "audio/master_volume.h"

namespace gd00 {

namespace {

const char* const kFiles[] = {
    "menu_up", "menu_down", "menu_select_1", "menu_select_2", "menu_confirm_1", "menu_confirm_2",
    "menu_important_select", "menu_bad_choice", "menu_oops", "menu_load_data", "menu_game_start",
    "menu_win", "menu_fail", "count_1", "count_2", "bug",
};
static_assert(sizeof(kFiles) / sizeof(kFiles[0]) == size_t(Sfx::Count), "a file per Sfx");

constexpr int kVoices = 6;

struct Clip {
    std::vector<float> pcm;  // interleaved stereo float
    int rate = 44100;
};

struct State {
    std::array<Clip, size_t(Sfx::Count)> clips;
    SDL_AudioDeviceID device = 0;
    std::array<SDL_AudioStream*, kVoices> voices{};
    size_t next = 0;
    float volume = 0.7f;
    bool audioInit = false;
};

State& st() {
    static State s;
    return s;
}

bool loadClip(const std::string& path, Clip& out) {
    SDL_AudioSpec spec{};
    Uint8* raw = nullptr;
    Uint32 len = 0;
    if (!SDL_LoadWAV(path.c_str(), &spec, &raw, &len)) return false;
    const SDL_AudioSpec want{SDL_AUDIO_F32, 2, spec.freq};
    Uint8* conv = nullptr;
    int convLen = 0;
    const bool ok = SDL_ConvertAudioSamples(&spec, raw, int(len), &want, &conv, &convLen);
    SDL_free(raw);
    if (!ok) return false;
    const float* f = reinterpret_cast<const float*>(conv);
    out.pcm.assign(f, f + size_t(convLen) / sizeof(float));
    out.rate = spec.freq;
    SDL_free(conv);
    return true;
}

}  // namespace

void sfxStart(const std::string& resDir) {
    State& s = st();
    if (s.device) return;
    if (!SDL_InitSubSystem(SDL_INIT_AUDIO)) {
        SDL_Log("gd00: sfx: no audio (%s)", SDL_GetError());
        return;
    }
    s.audioInit = true;
    int loaded = 0;
    for (size_t i = 0; i < s.clips.size(); ++i) {
        const std::string path = resDir + "/audio_effects/gd00_sfx_" + kFiles[i] + ".wav";
        if (loadClip(path, s.clips[i])) ++loaded;
        else SDL_Log("gd00: sfx: %s: %s", path.c_str(), SDL_GetError());
    }
    const SDL_AudioSpec spec{SDL_AUDIO_F32, 2, 48000};
    s.device = SDL_OpenAudioDevice(SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK, &spec);
    if (!s.device) {
        SDL_Log("gd00: sfx: cannot open the audio device (%s)", SDL_GetError());
        sfxStop();
        return;
    }
    // A few voices on the one device (SDL mixes them): quick moves overlap
    // instead of queueing up.
    for (SDL_AudioStream*& v : s.voices) {
        v = SDL_CreateAudioStream(&spec, nullptr);
        if (v) SDL_SetAudioStreamGain(v, s.volume * masterVolume()), SDL_BindAudioStream(s.device, v);
    }
    SDL_Log("gd00: sfx: %d of %zu sounds loaded", loaded, s.clips.size());
}

void sfxStop() {
    State& s = st();
    for (SDL_AudioStream*& v : s.voices) {
        if (v) SDL_DestroyAudioStream(v);
        v = nullptr;
    }
    if (s.device) SDL_CloseAudioDevice(s.device);
    s.device = 0;
    for (Clip& c : s.clips) c.pcm.clear();
    if (s.audioInit) SDL_QuitSubSystem(SDL_INIT_AUDIO);
    s.audioInit = false;
}

void sfx(Sfx which) {
    State& s = st();
    if (!s.device || which >= Sfx::Count) return;
    const Clip& c = s.clips[size_t(which)];
    if (c.pcm.empty()) return;
    // A free voice, else the one used longest ago.
    SDL_AudioStream* v = nullptr;
    for (size_t k = 0; k < s.voices.size() && !v; ++k) {
        SDL_AudioStream* t = s.voices[(s.next + k) % s.voices.size()];
        if (t && SDL_GetAudioStreamQueued(t) == 0) v = t, s.next = (s.next + k + 1) % s.voices.size();
    }
    if (!v) {
        v = s.voices[s.next];
        s.next = (s.next + 1) % s.voices.size();
        if (v) SDL_ClearAudioStream(v);
    }
    if (!v) return;
    const SDL_AudioSpec src{SDL_AUDIO_F32, 2, c.rate};
    SDL_SetAudioStreamFormat(v, &src, nullptr);
    SDL_SetAudioStreamGain(v, s.volume * masterVolume());  // the MASTER volume as it is now
    SDL_PutAudioStreamData(v, c.pcm.data(), int(c.pcm.size() * sizeof(float)));
}

void sfxSetVolume(float v) {
    State& s = st();
    s.volume = v < 0 ? 0 : v > 1 ? 1 : v;
    for (SDL_AudioStream* t : s.voices)
        if (t) SDL_SetAudioStreamGain(t, s.volume * masterVolume());
}

}  // namespace gd00
