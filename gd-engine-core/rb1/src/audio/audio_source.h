// SPDX-License-Identifier: LicenseRef-GDE-PolyForm-NC-1.0.0-plus-terms
// Guitar Dream Engine, https://github.com/mbracali/prj-gd-engine. See LICENSE and LICENSE-ADDITIONAL-TERMS.md.
#pragma once

#include <cstdint>

// What a Rock Band 1 song decodes to inside the reader (audio/vorbis_stream.h):
// a .mogg's multichannel Ogg Vorbis. Promoted from gd-game-05's audio_source.h
// and kept in namespace gd::core::rb1 so a host's own AudioSource does not clash.

namespace gd::core::rb1 {

class AudioSource {
public:
    virtual ~AudioSource() = default;
    virtual int channels() const = 0;
    virtual int sampleRate() const = 0;
    // Decodes up to `frames` frames into one float buffer per channel;
    // returns the count decoded (less than asked only at the end).
    virtual int decode(float* const* channelBuffers, int frames) = 0;
    // Seeks to a frame. Sources that cannot seek return false.
    virtual bool seek(uint64_t /*frame*/) { return false; }
};

}  // namespace gd::core::rb1
