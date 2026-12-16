// SPDX-License-Identifier: LicenseRef-GDE-PolyForm-NC-1.0.0-plus-terms
// Guitar Dream Engine, https://github.com/mbracali/prj-gd-engine. See LICENSE and LICENSE-ADDITIONAL-TERMS.md.
#include "ui_sounds.h"

#include <cstddef>

// The sound pack (cmake gdul_embed of res/sounds/*.wav).
#define GDUL_SOUND(sym) extern const unsigned char sym[]; extern const std::size_t sym##Size;
GDUL_SOUND(kSfxMenuUp)
GDUL_SOUND(kSfxMenuDown)
GDUL_SOUND(kSfxMenuSelect1)
GDUL_SOUND(kSfxMenuSelect2)
GDUL_SOUND(kSfxMenuGameStart)
GDUL_SOUND(kSfxMenuBadChoice)
GDUL_SOUND(kSfxMenuConfirm1)
GDUL_SOUND(kSfxMenuImportantSelect)
GDUL_SOUND(kSfxMenuLoadData)
GDUL_SOUND(kSfxMenuOops)
GDUL_SOUND(kSfxBug)
#undef GDUL_SOUND

namespace {

const char* const kRoles[] = {"up", "down", "select", "back", "play", "error", "confirm", "important", "load data", "oops", "bug"};
static_assert(sizeof(kRoles) / sizeof(kRoles[0]) == size_t(UiSound::Count), "a name per UiSound");
constexpr float kGain = 0.6f;  // the menu sounds under the games' own levels

struct Packed {
    UiSound role;
    const unsigned char* data;
    const std::size_t* size;
};
const Packed kPack[] = {
    {UiSound::Up, kSfxMenuUp, &kSfxMenuUpSize},
    {UiSound::Down, kSfxMenuDown, &kSfxMenuDownSize},
    {UiSound::Select, kSfxMenuSelect1, &kSfxMenuSelect1Size},
    {UiSound::Back, kSfxMenuSelect2, &kSfxMenuSelect2Size},
    {UiSound::Play, kSfxMenuGameStart, &kSfxMenuGameStartSize},
    {UiSound::Error, kSfxMenuBadChoice, &kSfxMenuBadChoiceSize},
    {UiSound::Confirm, kSfxMenuConfirm1, &kSfxMenuConfirm1Size},
    {UiSound::Important, kSfxMenuImportantSelect, &kSfxMenuImportantSelectSize},
    {UiSound::LoadData, kSfxMenuLoadData, &kSfxMenuLoadDataSize},
    {UiSound::Oops, kSfxMenuOops, &kSfxMenuOopsSize},
    {UiSound::Bug, kSfxBug, &kSfxBugSize},
};

}  // namespace

int UiSounds::load() {
    if (count() > 0) return count();
    for (const Packed& p : kPack) {
        SDL_AudioSpec spec{};
        Uint8* raw = nullptr;
        Uint32 len = 0;
        if (!SDL_LoadWAV_IO(SDL_IOFromConstMem(p.data, *p.size), true, &spec, &raw, &len)) {
            SDL_Log("gdul: menu sound %s: %s", kRoles[size_t(p.role)], SDL_GetError());
            continue;
        }
        const SDL_AudioSpec want{SDL_AUDIO_F32, 2, spec.freq};
        Uint8* conv = nullptr;
        int convLen = 0;
        if (SDL_ConvertAudioSamples(&spec, raw, int(len), &want, &conv, &convLen)) {
            const float* f = reinterpret_cast<const float*>(conv);
            clips_[size_t(p.role)].push_back({std::vector<float>(f, f + size_t(convLen) / sizeof(float)), spec.freq});
            SDL_free(conv);
        } else {
            SDL_Log("gdul: menu sound %s: %s", kRoles[size_t(p.role)], SDL_GetError());
        }
        SDL_free(raw);
    }
    return count();
}

void UiSounds::clear() {
    close();
    for (auto& c : clips_) c.clear();
}

int UiSounds::count() const {
    int n = 0;
    for (const auto& c : clips_) n += int(c.size());
    return n;
}

bool UiSounds::open() {
    if (device_ || count() == 0) return device_ != 0;
    if (!audioInit_) {
        if (!SDL_InitSubSystem(SDL_INIT_AUDIO)) {
            SDL_Log("gdul: menu sounds: no audio (%s)", SDL_GetError());
            return false;
        }
        audioInit_ = true;
    }
    const SDL_AudioSpec spec{SDL_AUDIO_F32, 2, 48000};
    device_ = SDL_OpenAudioDevice(SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK, &spec);
    if (!device_) {
        SDL_Log("gdul: menu sounds: cannot open the audio device (%s)", SDL_GetError());
        close();
        return false;
    }
    // A few streams on the one device (SDL mixes them): quick moves overlap
    // as in the game's menus instead of queueing up.
    for (SDL_AudioStream*& s : streams_) {
        s = SDL_CreateAudioStream(&spec, nullptr);
        if (s) {
            SDL_SetAudioStreamGain(s, kGain);
            SDL_BindAudioStream(device_, s);
        }
    }
    return true;
}

void UiSounds::close() {
    for (SDL_AudioStream*& s : streams_) {
        if (s) SDL_DestroyAudioStream(s);
        s = nullptr;
    }
    if (device_) SDL_CloseAudioDevice(device_);
    device_ = 0;
    if (audioInit_) SDL_QuitSubSystem(SDL_INIT_AUDIO);
    audioInit_ = false;
}

void UiSounds::play(UiSound s) {
    const auto& set = clips_[size_t(s)];
    if (set.empty() || (!device_ && !open())) return;
    const Clip& c = set.front();
    // The stream that is free (else the one used longest ago).
    SDL_AudioStream* stream = nullptr;
    for (size_t k = 0; k < streams_.size() && !stream; ++k) {
        SDL_AudioStream* t = streams_[(next_ + k) % streams_.size()];
        if (t && SDL_GetAudioStreamQueued(t) == 0) stream = t, next_ = (next_ + k + 1) % streams_.size();
    }
    if (!stream) {
        stream = streams_[next_];
        next_ = (next_ + 1) % streams_.size();
        if (stream) SDL_ClearAudioStream(stream);
    }
    if (!stream) return;
    const SDL_AudioSpec src{SDL_AUDIO_F32, 2, c.rate};
    SDL_SetAudioStreamFormat(stream, &src, nullptr);
    SDL_PutAudioStreamData(stream, c.pcm.data(), int(c.pcm.size() * sizeof(float)));
    if (logging_) SDL_Log("gdul: menu sound %s (%d ms)", kRoles[size_t(s)], int(c.pcm.size() / 2 * 1000 / size_t(c.rate)));
}
