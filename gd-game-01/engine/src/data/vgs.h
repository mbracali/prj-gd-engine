// SPDX-License-Identifier: LicenseRef-GDE-PolyForm-NC-1.0.0-plus-terms
// Guitar Dream Engine, https://github.com/mbracali/prj-gd-engine. See LICENSE and LICENSE-ADDITIONAL-TERMS.md.
#pragma once

#include <array>
#include <cstdint>
#include <string>
#include <vector>

#include <memory>

#include "data/bytes.h"

// A float PCM source VgsStream can play without a VGS buffer (additive songs:
// a foreign game's reader AudioStream). decode() fills `frames` per channel,
// padding silence past the end; seek() is in the source's own frames. Lets GH1
// stream + resample a foreign song on the audio thread instead of transcoding
// the whole song to VGS up front (GDALL-042: fast load, no FPS collapse).
struct PcmSource {
    virtual ~PcmSource() = default;
    virtual int channels() const = 0;
    virtual int sampleRate() const = 0;       // the source's own rate
    virtual uint64_t lengthFrames() const = 0;  // length in source frames
    virtual void decode(float* const* out, int frames) = 0;
    virtual void seek(uint64_t frame) = 0;
};

// Streaming decoder for .vgs multitrack audio: 16-byte PS-ADPCM blocks whose
// second byte holds the channel ID (VAGFileReader_New, FUN_0021d7c0). It also
// has a second mode: wrapping a PcmSource it resamples to 44.1 kHz on the fly
// (so a foreign additive song streams like a native VGS instead of a big
// up-front transcode), presenting the same channels()/sampleRate()/decode()/
// seek() interface the mixer uses either way.
class VgsStream {
public:
    // Throws std::runtime_error on malformed input.
    explicit VgsStream(Bytes data);
    // Streaming mode: resample `src` to GH1's 44.1 kHz as the mixer pulls it.
    explicit VgsStream(std::unique_ptr<PcmSource> src);

    int channels() const { return src_ ? src_->channels() : static_cast<int>(channels_.size()); }
    int sampleRate() const { return src_ ? kStreamRate : sampleRate_; }
    uint64_t lengthFrames() const;

    // Decodes the next `frames` samples of every channel into out[ch][0..frames).
    // Channels that run out are padded with silence.
    void decode(float* const* out, int frames);
    // Restarts decoding at `frame` (block-aligned decoder state is reset).
    void seek(uint64_t frame);

private:
    struct Channel {
        std::vector<uint32_t> blocks;  // byte offsets of this channel's blocks
        size_t nextBlock = 0;
        std::array<int16_t, 28> samples{};
        int pos = 28;  // index into samples; 28 = need a new block
        int s1 = 0, s2 = 0;
    };
    void decodeBlock(Channel& ch);

    // --- streaming (PcmSource) mode ---
    static constexpr int kStreamRate = 44100;  // GH1's mixer rate
    void decodeStream(float* const* out, int frames);
    void streamEnsure(uint64_t upToFrame);  // decode source up to (exclusive) this absolute frame
    std::unique_ptr<PcmSource> src_;
    double streamRatio_ = 1;   // source frames per output frame (srcRate / 44100)
    double streamPhase_ = 0;   // absolute source-frame position of the next output sample
    uint64_t streamBufStart_ = 0;  // absolute source frame of streamBuf_[c][0]
    uint64_t streamDecoded_ = 0;   // absolute next source frame to decode (== bufStart + buffered)
    std::vector<std::vector<float>> streamBuf_;  // a sliding window of decoded source frames, per channel

    Bytes data_;
    std::vector<Channel> channels_;
    int sampleRate_ = 44100;
    uint64_t lengthFrames_ = 0;
};
