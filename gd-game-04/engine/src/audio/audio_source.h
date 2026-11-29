// SPDX-License-Identifier: LicenseRef-GDE-PolyForm-NC-1.0.0-plus-terms
// Guitar Dream Engine, https://github.com/mbracali/prj-gd-engine. See LICENSE and LICENSE-ADDITIONAL-TERMS.md.
#pragma once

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
    // The source's length in ms (0: unknown). For the Custom Songs preview.
    virtual double durationMs() const { return 0; }
    // Repositions to `ms` for a preview; false if the source cannot seek or the
    // position is past the end (a native SongStream is seeked at open instead).
    virtual bool seek(double ms) {
        (void)ms;
        return false;
    }
};
