// SPDX-License-Identifier: LicenseRef-GDE-PolyForm-NC-1.0.0-plus-terms
// Guitar Dream Engine, https://github.com/mbracali/prj-gd-engine. See LICENSE and LICENSE-ADDITIONAL-TERMS.md.
#pragma once

#include <cstdint>
#include <memory>
#include <string>

#include "audio/audio_source.h"
#include "data/bytes.h"

struct stb_vorbis;

// A multichannel Ogg Vorbis stream decoded with stb_vorbis
// (third_party/stb_vorbis), from a .mogg held in memory. GH2's song moggs are
// 4-6 channels at 32000, 32250 or 44100 Hz [C data]. Not thread-safe: one
// thread decodes (the mixer's worker).
class VorbisStream final : public AudioSource {
public:
    // Takes the whole .mogg file; throws std::runtime_error when it is not a
    // plain mogg or its Vorbis headers do not decode.
    explicit VorbisStream(Bytes mogg);
    ~VorbisStream() override;
    VorbisStream(const VorbisStream&) = delete;
    VorbisStream& operator=(const VorbisStream&) = delete;

    int channels() const override { return channels_; }
    int sampleRate() const override { return rate_; }
    uint64_t lengthFrames() const override { return length_; }
    // Decodes up to `frames` frames into one buffer per channel; returns the
    // count decoded (less than asked only at the end of the stream).
    int decode(float* const* channelBuffers, int frames) override;
    bool seek(uint64_t frame) override;

private:
    Bytes data_;
    stb_vorbis* v_ = nullptr;
    int channels_ = 0, rate_ = 0;
    uint64_t length_ = 0;
};

// A version 12 mogg (RB2's songs) whose cipher is not known yet (data/mogg.h
// U-C2-1): silence with the song's channels and its seek map's length, so the
// song runs on its clock (chart, judging, score) without its sound.
class SilentMogg final : public AudioSource {
public:
    SilentMogg(int channels, int rate, uint64_t frames) : channels_(channels), rate_(rate), length_(frames) {}
    int channels() const override { return channels_; }
    int sampleRate() const override { return rate_; }
    uint64_t lengthFrames() const override { return length_; }
    int decode(float* const* channelBuffers, int frames) override;
    bool seek(uint64_t frame) override { pos_ = frame < length_ ? frame : length_; return true; }

private:
    int channels_, rate_;
    uint64_t length_, pos_ = 0;
};

// A song's mogg: its VorbisStream, or for a version 12 mogg a SilentMogg of
// `channels` (songs.dtb's pans; 2 when 0) logged once per song.
std::unique_ptr<AudioSource> openSongMogg(Bytes mogg, int channels, const std::string& name);

// Reads only the Vorbis identification header of a .mogg's first bytes:
// channels and sample rate (for the self-test). Throws on a bad file.
void probeMogg(const uint8_t* data, size_t size, int& channels, int& rate);
