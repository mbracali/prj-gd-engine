// SPDX-License-Identifier: LicenseRef-GDE-PolyForm-NC-1.0.0-plus-terms
// Guitar Dream Engine, https://github.com/mbracali/prj-gd-engine. See LICENSE and LICENSE-ADDITIONAL-TERMS.md.
#include "data/vgs.h"

#include <algorithm>
#include <stdexcept>

namespace {

constexpr int kFilters[5][2] = {{0, 0}, {60, 0}, {115, -52}, {98, -55}, {122, -60}};
constexpr size_t kHeaderSize = 0x80;
constexpr size_t kBlockSize = 16;

}  // namespace

VgsStream::VgsStream(Bytes data) : data_(std::move(data)) {
    ByteReader r(data_);
    if (r.str(4) != "VgS!") throw std::runtime_error("not a VGS file");
    if (r.u32le() != 2) throw std::runtime_error("unsupported VGS version");
    std::vector<uint32_t> declared;
    for (int i = 0; i < 15; ++i) {
        uint32_t rate = r.u32le(), blocks = r.u32le();
        if (rate == 0) break;
        if (channels_.empty()) sampleRate_ = static_cast<int>(rate);
        else if (static_cast<int>(rate) != sampleRate_) throw std::runtime_error("VGS channels differ in sample rate");
        channels_.emplace_back();
        declared.push_back(blocks);
    }
    if (channels_.empty()) throw std::runtime_error("VGS file has no channels");
    for (size_t i = 0; i < channels_.size(); ++i) channels_[i].blocks.reserve(declared[i]);

    for (size_t off = kHeaderSize; off + kBlockSize <= data_.size(); off += kBlockSize) {
        size_t ch = data_[off + 1] & 0x7F;
        if (ch < channels_.size()) channels_[ch].blocks.push_back(static_cast<uint32_t>(off));
    }
    for (const auto& ch : channels_) lengthFrames_ = std::max<uint64_t>(lengthFrames_, ch.blocks.size() * 28);
}

void VgsStream::decodeBlock(Channel& ch) {
    ch.pos = 0;
    if (ch.nextBlock >= ch.blocks.size()) {
        ch.samples.fill(0);
        return;
    }
    const uint8_t* b = &data_[ch.blocks[ch.nextBlock++]];
    int shift = b[0] & 0x0F;
    int filter = std::min(b[0] >> 4, 4);
    int f0 = kFilters[filter][0], f1 = kFilters[filter][1];
    for (int i = 0; i < 28; ++i) {
        int nibble = (b[2 + i / 2] >> ((i & 1) * 4)) & 0x0F;
        int s = static_cast<int16_t>(nibble << 12) >> shift;
        s += (ch.s1 * f0 + ch.s2 * f1 + 32) >> 6;
        s = std::clamp(s, -32768, 32767);
        ch.samples[i] = static_cast<int16_t>(s);
        ch.s2 = ch.s1;
        ch.s1 = s;
    }
}

// --- streaming (PcmSource) mode: resample a foreign reader's float stream to
// GH1's 44.1 kHz as the mixer pulls it, instead of transcoding the whole song
// to VGS up front (GDALL-042). The source is decoded in small chunks on demand,
// so load is instant and the per-frame cost stays bounded (no FPS collapse). ---
VgsStream::VgsStream(std::unique_ptr<PcmSource> src) : src_(std::move(src)) {
    const int rate = src_ ? src_->sampleRate() : kStreamRate;
    streamRatio_ = double(rate > 0 ? rate : kStreamRate) / double(kStreamRate);
    streamBuf_.assign(src_ ? size_t(std::max(0, src_->channels())) : 0, {});
}

uint64_t VgsStream::lengthFrames() const {
    if (!src_) return lengthFrames_;
    const double rate = src_->sampleRate() > 0 ? double(src_->sampleRate()) : double(kStreamRate);
    return uint64_t(double(src_->lengthFrames()) * double(kStreamRate) / rate);
}

void VgsStream::streamEnsure(uint64_t upToFrame) {
    if (upToFrame <= streamDecoded_) return;
    const int nch = src_->channels();
    constexpr int kChunk = 2048;
    std::vector<float*> ptr(size_t(nch), nullptr);
    while (streamDecoded_ < upToFrame) {
        const size_t old = streamBuf_.empty() ? 0 : streamBuf_[0].size();
        for (int c = 0; c < nch; ++c) {
            streamBuf_[size_t(c)].resize(old + kChunk);
            ptr[size_t(c)] = streamBuf_[size_t(c)].data() + old;
        }
        src_->decode(ptr.data(), kChunk);  // always fills kChunk (silence past the end)
        streamDecoded_ += kChunk;
    }
}

void VgsStream::decodeStream(float* const* out, int frames) {
    const int nch = src_->channels();
    if (nch <= 0) return;
    // Drop the consumed prefix so the sliding window stays small (playback is
    // monotonic; the mixer never seeks the song stream backwards).
    const uint64_t keep = uint64_t(streamPhase_);
    if (keep > streamBufStart_ && !streamBuf_.empty()) {
        const size_t drop = size_t(keep - streamBufStart_);
        for (auto& v : streamBuf_) {
            if (drop < v.size()) v.erase(v.begin(), v.begin() + ptrdiff_t(drop));
            else v.clear();
        }
        streamBufStart_ = keep;
        if (streamDecoded_ < keep) streamDecoded_ = keep;
    }
    for (int t = 0; t < frames; ++t) {
        const double sp = streamPhase_;
        const uint64_t i0 = uint64_t(sp);
        const float frac = float(sp - double(i0));
        streamEnsure(i0 + 2);
        const size_t k = size_t(i0 - streamBufStart_);
        for (int c = 0; c < nch; ++c) {
            const float a = streamBuf_[size_t(c)][k];
            const float b = streamBuf_[size_t(c)][k + 1];
            out[c][t] = a + frac * (b - a);
        }
        streamPhase_ += streamRatio_;
    }
}

void VgsStream::decode(float* const* out, int frames) {
    if (src_) {
        decodeStream(out, frames);
        return;
    }
    for (size_t c = 0; c < channels_.size(); ++c) {
        Channel& ch = channels_[c];
        for (int i = 0; i < frames; ++i) {
            if (ch.pos == 28) decodeBlock(ch);
            out[c][i] = ch.samples[ch.pos++] * (1.0f / 32768.0f);
        }
    }
}

void VgsStream::seek(uint64_t frame) {
    if (src_) {
        streamPhase_ = double(frame) * streamRatio_;
        const uint64_t sf = uint64_t(streamPhase_);
        src_->seek(sf);
        for (auto& v : streamBuf_) v.clear();
        streamBufStart_ = sf;
        streamDecoded_ = sf;
        return;
    }
    for (Channel& ch : channels_) {
        ch.nextBlock = std::min<size_t>(frame / 28, ch.blocks.size());
        ch.s1 = ch.s2 = 0;
        ch.pos = 28;
        if (frame % 28 && ch.nextBlock < ch.blocks.size()) {
            decodeBlock(ch);
            ch.pos = static_cast<int>(frame % 28);
        }
    }
}
