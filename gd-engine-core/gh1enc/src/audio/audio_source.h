// SPDX-License-Identifier: LicenseRef-GDE-PolyForm-NC-1.0.0-plus-terms
// Guitar Dream Engine, https://github.com/mbracali/prj-gd-engine. See LICENSE and LICENSE-ADDITIONAL-TERMS.md.
#pragma once

namespace gd::core::gh1enc {

// What the mixer plays (audio/mixer.h): a song's multichannel Vorbis
// (audio/vorbis_stream.h) or a video's soundtrack (video/wmv_player.cpp).
// decode() runs on the mixer's worker thread only.
class AudioSource {
public:
    virtual ~AudioSource() = default;
    virtual int channels() const = 0;
    virtual int sampleRate() const = 0;
    // Decodes up to `frames` frames into one float buffer per channel;
    // returns the count decoded (less than asked only at the end).
    virtual int decode(float* const* channelBuffers, int frames) = 0;
    // False while the source has no data yet (a live feed): the mixer waits, not silence.
    virtual bool ready(int /*frames*/) { return true; }
};

}  // namespace gd::core::gh1enc
