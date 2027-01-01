// SPDX-License-Identifier: LicenseRef-GDE-PolyForm-NC-1.0.0-plus-terms
// Guitar Dream Engine, https://github.com/mbracali/prj-gd-engine. See LICENSE and LICENSE-ADDITIONAL-TERMS.md.
#include "video/wmv_player.h"

#include <SDL3/SDL.h>

#include <cstdlib>
#include <stdexcept>

#include "app_ids.h"
#include "audio/mixer.h"
#include "data/game_data.h"
#include "input/input.h"
#include "render/canvas.h"
#include "render/core_backend.h"

#if GD09_VIDEO

#include <algorithm>
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstddef>
#include <cstring>
#include <deque>
#include <mutex>
#include <optional>
#include <thread>
#include <vector>

#include "audio/audio_source.h"
#include "devaids/screenshot.h"
#include "render/rmath.h"
#include "render/standard_shader.h"

extern "C" {
#include <libavcodec/avcodec.h>
#include <libavformat/avformat.h>
#include <libavutil/avutil.h>
}

namespace {

std::string avError(int code) {
    char text[AV_ERROR_MAX_STRING_SIZE] = {};
    av_strerror(code, text, sizeof text);
    return text;
}

// One decoded picture: tightly packed YUV 4:2:0 planes.
struct Frame {
    double ms = 0;  // presentation time from the start of the video
    int w = 0, h = 0;
    std::vector<uint8_t> y, u, v;
};

void copyPlane(std::vector<uint8_t>& dst, const uint8_t* src, int pitch, int w, int h) {
    dst.resize(size_t(w) * size_t(h));
    for (int row = 0; row < h; ++row) std::memcpy(&dst[size_t(row) * size_t(w)], src + ptrdiff_t(row) * pitch, size_t(w));
}

// The soundtrack between the decode thread (producer) and the mixer's
// worker (AudioSource::decode): interleaved float samples.
struct SoundQueue {
    std::mutex m;
    std::condition_variable cv;
    std::deque<float> samples;
    int channels = 2;
    bool ended = false;
    std::atomic<bool> abort{false};
};

class SoundSource final : public AudioSource {
public:
    SoundSource(std::shared_ptr<SoundQueue> q, int rate) : q_(std::move(q)), rate_(rate) {}
    int channels() const override { return q_->channels; }
    int sampleRate() const override { return rate_; }
    int decode(float* const* out, int frames) override {
        std::unique_lock lock(q_->m);
        const size_t ch = size_t(q_->channels);
        while (!q_->abort && !q_->ended && q_->samples.size() < size_t(frames) * ch)
            q_->cv.wait_for(lock, std::chrono::milliseconds(20));
        const int n = int(std::min<size_t>(size_t(frames), q_->samples.size() / ch));
        for (int i = 0; i < n; ++i)
            for (size_t c = 0; c < ch; ++c) {
                out[c][i] = q_->samples.front();
                q_->samples.pop_front();
            }
        lock.unlock();
        q_->cv.notify_all();
        return n;
    }

private:
    std::shared_ptr<SoundQueue> q_;
    int rate_;
};

// Disc file reads for FFmpeg's custom I/O.
int readPacket(void* opaque, uint8_t* buf, int size) {
    auto* f = static_cast<std::pair<DiscFile*, uint64_t>*>(opaque);
    size_t n = 0;
    try {
        n = f->first->read(f->second, buf, size_t(size));
    } catch (const std::exception&) {
        return AVERROR(EIO);
    }
    f->second += n;
    return n ? int(n) : AVERROR_EOF;
}

int64_t seekPacket(void* opaque, int64_t offset, int whence) {
    auto* f = static_cast<std::pair<DiscFile*, uint64_t>*>(opaque);
    const int64_t size = int64_t(f->first->size());
    switch (whence & ~AVSEEK_FORCE) {
    case AVSEEK_SIZE: return size;
    case SEEK_SET: break;
    case SEEK_CUR: offset += int64_t(f->second); break;
    case SEEK_END: offset += size; break;
    default: return -1;
    }
    if (offset < 0) return -1;
    f->second = uint64_t(offset);
    return offset;
}

constexpr size_t kQueueFrames = 24;     // decoded pictures kept ahead (~0.4 s at 59.94 fps)
constexpr size_t kQueueFramesMax = 240;  // ... more while the sound runs short (an uneven interleave)

}  // namespace

struct WmvPlayer::Impl {
    std::unique_ptr<DiscFile> file;
    std::pair<DiscFile*, uint64_t> io{nullptr, 0};
    std::string name;
    AVFormatContext* fmt = nullptr;
    AVCodecContext* vctx = nullptr;
    AVCodecContext* actx = nullptr;
    int vIndex = -1, aIndex = -1;
    double startMs = 0;  // the earliest stream start
    AVPacket* pkt = nullptr;
    AVFrame* frame = nullptr;
    bool decodeErrorLogged = false;

    // Between the decode thread and the player.
    std::mutex m;
    std::condition_variable cv;
    std::deque<Frame> frames;
    bool videoEnded = false;
    std::atomic<bool> abort{false};
    std::shared_ptr<SoundQueue> sound = std::make_shared<SoundQueue>();
    std::thread thread;
    // A looping movie (MoviePanel (loop TRUE), video only): at the end the
    // file starts again, its pictures' times going on from the last one.
    bool loop = false;
    double loopBaseMs = 0, lastMs = 0, frameMs = 33.4;

    ~Impl() { close(); }

    void close() {
        stopThread();
        av_frame_free(&frame);
        av_packet_free(&pkt);
        avcodec_free_context(&vctx);
        avcodec_free_context(&actx);
        if (fmt) {
            AVIOContext* pb = fmt->pb;
            avformat_close_input(&fmt);
            if (pb) av_freep(&pb->buffer);
            avio_context_free(&pb);
        }
        file.reset();
    }

    void stopThread() {
        abort = true;
        sound->abort = true;
        cv.notify_all();
        sound->cv.notify_all();
        if (thread.joinable()) thread.join();
    }

    double toMs(int64_t pts, int stream) const {
        if (pts == AV_NOPTS_VALUE) return -1;
        return double(pts) * av_q2d(fmt->streams[stream]->time_base) * 1000.0 - startMs;
    }

    AVCodecContext* openDecoder(int stream, std::string& error) {
        const AVCodec* codec = avcodec_find_decoder(fmt->streams[stream]->codecpar->codec_id);
        if (!codec) {
            error = std::string("no decoder for ") + avcodec_get_name(fmt->streams[stream]->codecpar->codec_id);
            return nullptr;
        }
        AVCodecContext* c = avcodec_alloc_context3(codec);
        int r = c ? avcodec_parameters_to_context(c, fmt->streams[stream]->codecpar) : AVERROR(ENOMEM);
        if (r >= 0) {
            c->pkt_timebase = fmt->streams[stream]->time_base;
            r = avcodec_open2(c, codec, nullptr);
        }
        if (r < 0) {
            error = std::string(codec->name) + ": " + avError(r);
            avcodec_free_context(&c);
        }
        return c;
    }

    // Pushes one picture, waiting while the queue is full (it may grow while
    // the sound queue runs short, so a sound that trails the pictures in the
    // file never stalls). Returns false when aborted.
    bool pushFrame(Frame&& f) {
        std::unique_lock lock(m);
        for (;;) {
            if (abort) return false;
            size_t limit = kQueueFrames;
            if (aIndex >= 0) {
                std::lock_guard sl(sound->m);
                const size_t lowSound = size_t(actx->sample_rate) * size_t(sound->channels) / 4;  // 0.25 s
                if (!sound->ended && sound->samples.size() < lowSound) limit = kQueueFramesMax;
            }
            if (frames.size() < limit) break;
            cv.wait_for(lock, std::chrono::milliseconds(20));
        }
        frames.push_back(std::move(f));
        return true;
    }

    // Receives the decoded pictures of the packets sent so far into `out`
    // (the player's queue, or a dump); false to stop.
    template <typename Sink>
    bool receiveVideo(Sink&& sink) {
        for (;;) {
            const int r = avcodec_receive_frame(vctx, frame);
            if (r == AVERROR(EAGAIN) || r == AVERROR_EOF) return true;
            if (r < 0) {
                logDecodeError(r);
                return true;
            }
            if (frame->format != AV_PIX_FMT_YUV420P && frame->format != AV_PIX_FMT_YUVJ420P) {
                SDL_Log("video %s: unexpected picture format %d", name.c_str(), frame->format);
                av_frame_unref(frame);
                return false;
            }
            Frame f;
            f.ms = toMs(frame->best_effort_timestamp, vIndex) + loopBaseMs;
            lastMs = f.ms;
            f.w = frame->width, f.h = frame->height;
            const int cw = (f.w + 1) / 2, ch = (f.h + 1) / 2;
            copyPlane(f.y, frame->data[0], frame->linesize[0], f.w, f.h);
            copyPlane(f.u, frame->data[1], frame->linesize[1], cw, ch);
            copyPlane(f.v, frame->data[2], frame->linesize[2], cw, ch);
            av_frame_unref(frame);
            if (!sink(std::move(f))) return false;
        }
    }

    void receiveSound() {
        while (avcodec_receive_frame(actx, frame) == 0) {
            const int n = frame->nb_samples, ch = sound->channels;
            const auto sf = AVSampleFormat(frame->format);
            const bool planar = av_sample_fmt_is_planar(sf);
            std::vector<float> buf(size_t(n) * size_t(ch));
            for (int i = 0; i < n; ++i)
                for (int c = 0; c < ch; ++c) {
                    const int plane = planar ? c : 0, at = planar ? i : i * ch + c;
                    float v = 0;
                    switch (av_get_packed_sample_fmt(sf)) {
                    case AV_SAMPLE_FMT_FLT: v = reinterpret_cast<const float*>(frame->extended_data[plane])[at]; break;
                    case AV_SAMPLE_FMT_S16: v = reinterpret_cast<const int16_t*>(frame->extended_data[plane])[at] / 32768.0f; break;
                    case AV_SAMPLE_FMT_S32: v = float(reinterpret_cast<const int32_t*>(frame->extended_data[plane])[at] / 2147483648.0); break;
                    default: break;
                    }
                    buf[size_t(i) * size_t(ch) + size_t(c)] = v;
                }
            av_frame_unref(frame);
            {
                std::lock_guard lock(sound->m);
                sound->samples.insert(sound->samples.end(), buf.begin(), buf.end());
            }
            sound->cv.notify_all();
        }
    }

    void logDecodeError(int r) {
        if (!decodeErrorLogged) SDL_Log("video %s: decode error: %s (later ones not logged)", name.c_str(), avError(r).c_str());
        decodeErrorLogged = true;
    }

    // The decode thread: demuxes and decodes both streams ahead of playback.
    void run() {
        auto sink = [this](Frame&& f) { return pushFrame(std::move(f)); };
        bool more = true;
        while (more && !abort) {
            const int r = av_read_frame(fmt, pkt);
            if (r < 0) break;
            if (pkt->stream_index == vIndex) {
                if (const int s = avcodec_send_packet(vctx, pkt); s < 0) logDecodeError(s);
                more = receiveVideo(sink);
            } else if (pkt->stream_index == aIndex) {
                if (const int s = avcodec_send_packet(actx, pkt); s < 0) logDecodeError(s);
                receiveSound();
            }
            av_packet_unref(pkt);
        }
        if (more && !abort && loop) {
            // The decoder's last pictures, then the file again from its start.
            for (;;) {
                avcodec_send_packet(vctx, nullptr);
                if (!receiveVideo(sink) || abort) break;
                avcodec_flush_buffers(vctx);
                if (av_seek_frame(fmt, vIndex, 0, AVSEEK_FLAG_BACKWARD) < 0) break;
                loopBaseMs = lastMs + frameMs;
                bool going = true;
                while (going && !abort) {
                    const int r = av_read_frame(fmt, pkt);
                    if (r < 0) break;
                    if (pkt->stream_index == vIndex) {
                        if (const int s2 = avcodec_send_packet(vctx, pkt); s2 < 0) logDecodeError(s2);
                        going = receiveVideo(sink);
                    }
                    av_packet_unref(pkt);
                }
                if (!going || abort) break;
            }
            more = false;
        }
        if (more && !abort) {  // the decoders' last pictures and samples
            avcodec_send_packet(vctx, nullptr);
            receiveVideo(sink);
            if (actx) {
                avcodec_send_packet(actx, nullptr);
                receiveSound();
            }
        }
        {
            std::lock_guard lock(m);
            videoEnded = true;
        }
        {
            std::lock_guard lock(sound->m);
            sound->ended = true;
        }
        cv.notify_all();
        sound->cv.notify_all();
    }
};

WmvPlayer::WmvPlayer() : impl_(std::make_unique<Impl>()) {}
WmvPlayer::~WmvPlayer() = default;

bool WmvPlayer::available() {
    static const bool ok = [] {
        const bool decoders = avcodec_find_decoder(AV_CODEC_ID_BINKVIDEO) && avcodec_find_decoder(AV_CODEC_ID_BINKAUDIO_RDFT) &&
                              avcodec_find_decoder(AV_CODEC_ID_BINKAUDIO_DCT) && av_find_input_format("bink");
        const unsigned v = avcodec_version();
        SDL_Log("video: FFmpeg libavcodec %u.%u.%u (%s)%s", v >> 16, (v >> 8) & 0xff, v & 0xff, avcodec_license(),
                decoders ? "" : ": no ASF / WMV3 / WMA v2 support in it, videos are skipped");
        return decoders;
    }();
    return ok;
}

bool WmvPlayer::open(const GameData& data, const std::string& discPath, std::string& error) {
    Impl& d = *impl_;
    d.close();
    d.abort = false;
    d.frames.clear();
    d.videoEnded = false;
    d.sound = std::make_shared<SoundQueue>();
    d.name = discPath;
    if (!available()) {
        error = "the FFmpeg libraries lack the decoders GH2's videos need";
        return false;
    }
    try {
        d.file = data.openDiscFile(discPath);
    } catch (const std::exception& ex) {
        error = ex.what();
        return false;
    }
    if (!d.file) {
        error = "not on the disc";
        return false;
    }
    d.io = {d.file.get(), 0};
    constexpr int kIoBuffer = 64 * 1024;
    auto* buffer = static_cast<uint8_t*>(av_malloc(kIoBuffer));
    AVIOContext* pb = buffer ? avio_alloc_context(buffer, kIoBuffer, 0, &d.io, &readPacket, nullptr, &seekPacket) : nullptr;
    d.fmt = avformat_alloc_context();
    if (!pb || !d.fmt) {
        if (pb) av_freep(&pb->buffer);
        else av_free(buffer);
        avio_context_free(&pb);
        error = "out of memory";
        return false;
    }
    d.fmt->pb = pb;
    d.fmt->flags |= AVFMT_FLAG_CUSTOM_IO;
    if (const int r = avformat_open_input(&d.fmt, discPath.c_str(), av_find_input_format("bink"), nullptr); r < 0) {
        // avformat_open_input frees the context, not the custom I/O.
        av_freep(&pb->buffer);
        avio_context_free(&pb);
        error = "not an ASF file: " + avError(r);
        return false;
    }
    if (const int r = avformat_find_stream_info(d.fmt, nullptr); r < 0) {
        error = "no stream information: " + avError(r);
        return false;
    }
    d.vIndex = av_find_best_stream(d.fmt, AVMEDIA_TYPE_VIDEO, -1, -1, nullptr, 0);
    d.aIndex = av_find_best_stream(d.fmt, AVMEDIA_TYPE_AUDIO, -1, -1, nullptr, 0);
    if (d.vIndex < 0) {
        error = "no video stream";
        return false;
    }
    if (!(d.vctx = d.openDecoder(d.vIndex, error))) return false;
    if (d.aIndex >= 0) {
        std::string audioError;
        d.actx = d.openDecoder(d.aIndex, audioError);
        if (!d.actx) SDL_Log("video %s: no sound (%s)", discPath.c_str(), audioError.c_str()), d.aIndex = -1;
        else d.sound->channels = std::clamp(d.actx->ch_layout.nb_channels, 1, 8);
    }
    d.startMs = 1e30;
    for (int s : {d.vIndex, d.aIndex}) {
        if (s < 0) continue;
        const AVStream* st = d.fmt->streams[s];
        d.startMs = std::min(d.startMs, st->start_time == AV_NOPTS_VALUE ? 0.0 : double(st->start_time) * av_q2d(st->time_base) * 1000.0);
    }
    d.pkt = av_packet_alloc();
    d.frame = av_frame_alloc();
    if (!d.pkt || !d.frame) {
        error = "out of memory";
        return false;
    }
    const AVStream* vs = d.fmt->streams[d.vIndex];
    SDL_Log("video %s: %s %dx%d %.2f fps, %s, %.1f s", discPath.c_str(), avcodec_get_name(vs->codecpar->codec_id), vs->codecpar->width,
            vs->codecpar->height, av_q2d(vs->avg_frame_rate.num ? vs->avg_frame_rate : vs->r_frame_rate),
            d.actx ? (std::string(avcodec_get_name(d.actx->codec_id)) + " " + std::to_string(d.actx->sample_rate) + " Hz " +
                      std::to_string(d.sound->channels) + " ch").c_str()
                   : "no sound",
            d.fmt->duration > 0 ? double(d.fmt->duration) / AV_TIME_BASE : 0.0);
    return true;
}

long long WmvPlayer::frameCount() const {
    const Impl& d = *impl_;
    if (!d.fmt || d.vIndex < 0) return -1;
    return d.fmt->streams[d.vIndex]->nb_frames;
}

bool WmvPlayer::hasSound() const { return impl_->actx != nullptr; }

int WmvPlayer::dumpFrames(int count, std::FILE* out) {
    Impl& d = *impl_;
    if (!d.fmt) return -1;
    int done = 0;
    auto sink = [&](Frame&& f) {
        if (out) {
            std::fwrite(f.y.data(), 1, f.y.size(), out);
            std::fwrite(f.u.data(), 1, f.u.size(), out);
            std::fwrite(f.v.data(), 1, f.v.size(), out);
        }
        return ++done < count;
    };
    bool more = true;
    while (more && av_read_frame(d.fmt, d.pkt) >= 0) {
        if (d.pkt->stream_index == d.vIndex) {
            if (const int s = avcodec_send_packet(d.vctx, d.pkt); s < 0) d.logDecodeError(s);
            more = d.receiveVideo(sink);
        }
        av_packet_unref(d.pkt);
    }
    if (more) {
        avcodec_send_packet(d.vctx, nullptr);
        d.receiveVideo(sink);
    }
    return done;
}

static std::function<void()>& movieOverlay() {
    static std::function<void()> fn;
    return fn;
}
void setMovieOverlay(std::function<void()> fn) { movieOverlay() = std::move(fn); }
static std::function<int()>& movieTick() {
    static std::function<int()> fn;
    return fn;
}
void setMovieTick(std::function<int()> fn) { movieTick() = std::move(fn); }

WmvPlayer::Result WmvPlayer::play(Canvas& canvas, Mixer& mixer, Input& input) {
    Impl& d = *impl_;
    if (!d.fmt) return Result::Failed;
    gfx::RenderDevice& dev = canvas.renderer().device();
    std::string error;
    const gfx::ProgramId program = dev.createProgram(gfx::Renderer::videoProgramDesc(), error);
    if (!program) {
        SDL_Log("video %s: the video shader does not compile: %s", d.name.c_str(), error.c_str());
        return Result::Failed;
    }
    const gfx::BufferId vbuf = dev.createBuffer(gfx::BufferKind::Vertex, 6 * sizeof(Vertex), nullptr, true);
    gfx::VertexLayout layout;
    layout.stride = sizeof(Vertex);
    layout.attribs[0] = {gfx::kAttribPos, 3, gfx::AttribType::Float, uint16_t(offsetof(Vertex, x))};
    layout.attribs[1] = {gfx::kAttribUv, 2, gfx::AttribType::Float, uint16_t(offsetof(Vertex, u))};
    layout.attribs[2] = {gfx::kAttribColor, 4, gfx::AttribType::UNorm8, uint16_t(offsetof(Vertex, r))};
    gfx::TextureId planes[3];
    int texW = 0, texH = 0;

    d.thread = std::thread([&d] { d.run(); });
    const bool sound = d.actx != nullptr;
    if (sound) {
        std::vector<Mixer::Track> tracks(size_t(d.sound->channels));
        if (tracks.size() == 2) tracks[0].pan = -1, tracks[1].pan = 1;
        // The sound's first sample plays at its own start time.
        const AVStream* as = d.fmt->streams[d.aIndex];
        const double soundStart = as->start_time == AV_NOPTS_VALUE ? 0.0 : double(as->start_time) * av_q2d(as->time_base) * 1000.0 - d.startMs;
        mixer.play(std::make_unique<SoundSource>(d.sound, d.actx->sample_rate), std::move(tracks), std::max(0.0, soundStart));
    }
    const uint64_t startNs = SDL_GetTicksNS();
    auto clockMs = [&] { return sound ? mixer.frameTimeMs() : double(SDL_GetTicksNS() - startNs) / 1e6; };

    Result result = Result::Finished;
    std::vector<InputEvent> actions;
    bool shown = false, running = true;
    int afterEnd = 0;
    while (running) {
        const uint64_t frameStart = SDL_GetTicksNS();
        SDL_Event e;
        actions.clear();
        bool click = false;
        while (SDL_PollEvent(&e)) {
            if (e.type == SDL_EVENT_QUIT) result = Result::Quit, running = false;
            // A left click skips (universal_mechanisms.md 1.1.1); a tap does through takeMenuTaps.
            if (e.type == SDL_EVENT_MOUSE_BUTTON_DOWN && e.button.button == SDL_BUTTON_LEFT && e.button.which != SDL_TOUCH_MOUSEID) click = true;
            input.handle(e, actions);
        }
        input.poll(SDL_GetTicksNS(), actions);
        if (!input.takeMenuTaps().empty()) click = true;
        // Skippable with green, red, Enter, Start, Esc, a click or a tap (universal_mechanisms.md 1.1.1, as gd01).
        for (const InputEvent& a : actions)
            if (a.down && (a.action == Action::Start || a.action == Action::Confirm || a.action == Action::Back || a.action == Action::Fret0 ||
                           a.action == Action::Fret1))
                click = true;
        if (click && running) result = Result::Skipped, running = false;
        if (!running) break;

        // The newest picture due by the sound's clock.
        const double now = clockMs();
        std::optional<Frame> due;
        bool ended = false;
        {
            std::lock_guard lock(d.m);
            while (!d.frames.empty() && d.frames.front().ms <= now) {
                due = std::move(d.frames.front());
                d.frames.pop_front();
            }
            ended = d.videoEnded && d.frames.empty();
        }
        d.cv.notify_all();
        if (due) {
            if (!planes[0] || texW != due->w || texH != due->h) {
                for (gfx::TextureId& t : planes) dev.destroyTexture(t), t = {};
                texW = due->w, texH = due->h;
                const int cw = (texW + 1) / 2, ch = (texH + 1) / 2;
                const gfx::TexLevel ly{due->y.data(), due->y.size()}, lu{due->u.data(), due->u.size()}, lv{due->v.data(), due->v.size()};
                planes[0] = dev.createTexture({texW, texH, 1, gfx::TexFormat::R8, gfx::TexKind::Tex2D}, &ly, error);
                planes[1] = dev.createTexture({cw, ch, 1, gfx::TexFormat::R8, gfx::TexKind::Tex2D}, &lu, error);
                planes[2] = dev.createTexture({cw, ch, 1, gfx::TexFormat::R8, gfx::TexKind::Tex2D}, &lv, error);
                if (!planes[0] || !planes[1] || !planes[2]) {
                    SDL_Log("video %s: cannot create the picture textures: %s", d.name.c_str(), error.c_str());
                    result = Result::Failed;
                    break;
                }
            } else {
                dev.updateTexture(planes[0], due->y.data(), size_t(texW));
                dev.updateTexture(planes[1], due->u.data(), size_t((texW + 1) / 2));
                dev.updateTexture(planes[2], due->v.data(), size_t((texW + 1) / 2));
            }
            shown = true;
        }
        // The end: GH2 shows two more frames after the last picture.
        if (ended && ++afterEnd > 2) break;

        canvas.begin(SDL_Color{0, 0, 0, 255});
        canvas.flush();
        if (shown) {
            // The picture at its own aspect inside the 1280x720 frame: RB's
            // 1280x720 videos fill it (intro (fill_width TRUE)), a 4:3 one
            // is pillarboxed. (The 4:3 squeeze GH2's 720x480 needed made
            // RB's intro narrow, wave 03.)
            const float aspect = texH > 0 ? float(texW) / float(texH) : 4.0f / 3;
            const float w = std::min(float(kScreenW), kScreenH * aspect), x0 = (kScreenW - w) / 2, x1 = x0 + w, y1 = kScreenH;
            const Vertex a{x0, 0, 0, 0, 0, 255, 255, 255, 255}, b{x1, 0, 0, 1, 0, 255, 255, 255, 255};
            const Vertex c{x1, y1, 0, 1, 1, 255, 255, 255, 255}, e2{x0, y1, 0, 0, 1, 255, 255, 255, 255};
            const Vertex quad[6] = {a, b, c, a, c, e2};
            dev.updateBuffer(vbuf, 0, quad, sizeof quad);
            gfx::DrawCall call;
            call.program = program;
            call.layout = &layout;
            call.vertices = vbuf;
            call.count = 6;
            for (int i = 0; i < 3; ++i) call.textures[i] = planes[i], call.samplers[i] = {gfx::Filter::Linear, gfx::Wrap::Clamp, 0};
            const gfx::Mat4 proj = gfx::Mat4::ortho2D(0, kScreenW, 0, kScreenH);
            call.uniforms[0] = {proj.m, sizeof proj.m};
            dev.draw(call);
            if (movieOverlay()) movieOverlay()();
            if (!movieTick() && captureDebugScreenshot(canvas, true, now)) result = Result::Quit, running = false;
        }
        if (movieTick() && running) {
            const int t = movieTick()();
            if (t & kMovieTickQuit) result = Result::Quit, running = false;
            else if (t & kMovieTickSkip) result = Result::Skipped, running = false;
        }
        canvas.end();
        // Without vsync (headless) keep to about 250 frames a second, as the app does.
        const uint64_t spent = SDL_GetTicksNS() - frameStart;
        if (spent < 4'000'000) SDL_DelayNS(4'000'000 - spent);
    }

    d.stopThread();
    if (sound) mixer.stop();
    for (gfx::TextureId t : planes) dev.destroyTexture(t);
    dev.destroyBuffer(vbuf);
    dev.destroyProgram(program);
    SDL_Log("video %s: %s", d.name.c_str(),
            result == Result::Finished ? "played to the end" : result == Result::Skipped ? "skipped" : result == Result::Quit ? "stopped (quit)" : "failed");
    return result;
}

// ---------------------------------------------------------------- MenuMovie

struct MenuMovie::Gl {
    gfx::RenderDevice* dev = nullptr;
    gfx::ProgramId program{};
    gfx::BufferId vbuf{};
    gfx::VertexLayout layout;
    gfx::TextureId planes[3]{};
    int w = 0, h = 0;
    gfx::TextureId rgba{};  // texture(): the picture as RGBA
    int rw = 0, rh = 0;
    std::vector<uint8_t> rgbaPixels;
    ~Gl() {
        if (!dev) return;
        dev->destroyTexture(rgba);
        for (gfx::TextureId t : planes) dev->destroyTexture(t);
        dev->destroyBuffer(vbuf);
        dev->destroyProgram(program);
    }
};

MenuMovie::MenuMovie() = default;
MenuMovie::~MenuMovie() { close(); }

void MenuMovie::close() {
    if (player_) player_->impl_->stopThread();
    player_.reset();
    gl_.reset();
    name_.clear();
    clockMs_ = 0, lastNs_ = 0;
}

bool MenuMovie::open(const GameData& data, const std::string& name, std::string& error) {
    close();
    auto p = std::make_unique<WmvPlayer>();
    if (!p->open(data, "videos/" + name, error)) return false;
    WmvPlayer::Impl& d = *p->impl_;
    d.loop = true;
    const AVStream* vs = d.fmt->streams[d.vIndex];
    const AVRational fr = vs->avg_frame_rate.num ? vs->avg_frame_rate : vs->r_frame_rate;
    if (fr.num > 0 && fr.den > 0) d.frameMs = 1000.0 * fr.den / fr.num;
    // The movie's own sound is not played ((audio FALSE); RB's have none).
    avcodec_free_context(&d.actx);
    d.aIndex = -1;
    d.thread = std::thread([&d] { d.run(); });
    player_ = std::move(p);
    name_ = name;
    return true;
}

bool MenuMovie::advance(void* out) {
    if (!player_) return false;
    WmvPlayer::Impl& d = *player_->impl_;
    // The clock runs while the movie is drawn: a pause (a song) holds it.
    const uint64_t now = SDL_GetTicksNS();
    if (lastNs_) clockMs_ += std::min(100.0, double(now - lastNs_) / 1e6);
    lastNs_ = now;
    std::optional<Frame>& due = *static_cast<std::optional<Frame>*>(out);
    {
        std::lock_guard lock(d.m);
        while (!d.frames.empty() && d.frames.front().ms <= clockMs_) {
            due = std::move(d.frames.front());
            d.frames.pop_front();
        }
    }
    d.cv.notify_all();
    return true;
}

uint32_t MenuMovie::texture(Canvas& canvas) {
    std::optional<Frame> due;
    if (!advance(&due)) return 0;
    gfx::RenderDevice& dev = canvas.renderer().device();
    if (!gl_) gl_ = std::make_unique<Gl>(), gl_->dev = &dev;
    Gl& g = *gl_;
    if (due && due->w > 0 && due->h > 0) {
        // YUV 4:2:0, limited range, BT.601 (the video shader's conversion) to RGBA.
        const int w = due->w, h = due->h, cw = (w + 1) / 2;
        g.rgbaPixels.resize(size_t(w) * size_t(h) * 4);
        for (int y = 0; y < h; ++y) {
            const uint8_t* yr = &due->y[size_t(y) * size_t(w)];
            const uint8_t* ur = &due->u[size_t(y / 2) * size_t(cw)];
            const uint8_t* vr = &due->v[size_t(y / 2) * size_t(cw)];
            uint8_t* o = &g.rgbaPixels[size_t(y) * size_t(w) * 4];
            for (int x = 0; x < w; ++x, o += 4) {
                const float Y = (yr[x] - 16.0f) * (255.0f / 219.0f);
                const float U = (ur[x / 2] - 128.0f) * (255.0f / 224.0f), V = (vr[x / 2] - 128.0f) * (255.0f / 224.0f);
                const auto c = [](float f) { return uint8_t(std::clamp(f + 0.5f, 0.0f, 255.0f)); };
                o[0] = c(Y + 1.402f * V), o[1] = c(Y - 0.344136f * U - 0.714136f * V), o[2] = c(Y + 1.772f * U), o[3] = 255;
            }
        }
        std::string error;
        if (!g.rgba || g.rw != w || g.rh != h) {
            dev.destroyTexture(g.rgba), g.rgba = {};
            const gfx::TexLevel l{g.rgbaPixels.data(), g.rgbaPixels.size()};
            g.rgba = dev.createTexture({w, h, 1, gfx::TexFormat::RGBA8, gfx::TexKind::Tex2D}, &l, error);
            g.rw = w, g.rh = h;
            if (!g.rgba) SDL_Log("video %s: no texture: %s", name_.c_str(), error.c_str());
        } else {
            dev.updateTexture(g.rgba, g.rgbaPixels.data(), size_t(w) * 4);
        }
        ++shown_;
    }
    return g.rgba.id;
}

bool MenuMovie::draw(Canvas& canvas) {
    std::optional<Frame> due;
    if (!advance(&due)) return false;
    gfx::RenderDevice& dev = canvas.renderer().device();
    std::string error;
    if (!gl_) gl_ = std::make_unique<Gl>(), gl_->dev = &dev;
    if (!gl_->vbuf) {
        gl_->program = dev.createProgram(gfx::Renderer::videoProgramDesc(), error);
        gl_->vbuf = dev.createBuffer(gfx::BufferKind::Vertex, 6 * sizeof(Vertex), nullptr, true);
        gl_->layout.stride = sizeof(Vertex);
        gl_->layout.attribs[0] = {gfx::kAttribPos, 3, gfx::AttribType::Float, uint16_t(offsetof(Vertex, x))};
        gl_->layout.attribs[1] = {gfx::kAttribUv, 2, gfx::AttribType::Float, uint16_t(offsetof(Vertex, u))};
        gl_->layout.attribs[2] = {gfx::kAttribColor, 4, gfx::AttribType::UNorm8, uint16_t(offsetof(Vertex, r))};
        if (!gl_->program) SDL_Log("video %s: the video shader does not compile: %s", name_.c_str(), error.c_str());
    }
    Gl& g = *gl_;
    if (!g.program) return false;
    if (due) {
        if (!g.planes[0] || g.w != due->w || g.h != due->h) {
            for (gfx::TextureId& t : g.planes) dev.destroyTexture(t), t = {};
            g.w = due->w, g.h = due->h;
            const int cw = (g.w + 1) / 2, ch = (g.h + 1) / 2;
            const gfx::TexLevel ly{due->y.data(), due->y.size()}, lu{due->u.data(), due->u.size()}, lv{due->v.data(), due->v.size()};
            g.planes[0] = dev.createTexture({g.w, g.h, 1, gfx::TexFormat::R8, gfx::TexKind::Tex2D}, &ly, error);
            g.planes[1] = dev.createTexture({cw, ch, 1, gfx::TexFormat::R8, gfx::TexKind::Tex2D}, &lu, error);
            g.planes[2] = dev.createTexture({cw, ch, 1, gfx::TexFormat::R8, gfx::TexKind::Tex2D}, &lv, error);
        } else {
            dev.updateTexture(g.planes[0], due->y.data(), size_t(g.w));
            dev.updateTexture(g.planes[1], due->u.data(), size_t((g.w + 1) / 2));
            dev.updateTexture(g.planes[2], due->v.data(), size_t((g.w + 1) / 2));
        }
    }
    if (!g.planes[0] || !g.planes[1] || !g.planes[2]) return false;
    canvas.flush();
    const float aspect = g.h > 0 ? float(g.w) / float(g.h) : 16.0f / 9;
    const float w = std::min(float(kScreenW), kScreenH * aspect), x0 = (kScreenW - w) / 2, x1 = x0 + w, y1 = kScreenH;
    const Vertex a{x0, 0, 0, 0, 0, 255, 255, 255, 255}, b{x1, 0, 0, 1, 0, 255, 255, 255, 255};
    const Vertex c{x1, y1, 0, 1, 1, 255, 255, 255, 255}, e2{x0, y1, 0, 0, 1, 255, 255, 255, 255};
    const Vertex quad[6] = {a, b, c, a, c, e2};
    dev.updateBuffer(g.vbuf, 0, quad, sizeof quad);
    gfx::DrawCall call;
    call.program = g.program;
    call.layout = &g.layout;
    call.vertices = g.vbuf;
    call.count = 6;
    for (int i = 0; i < 3; ++i) call.textures[i] = g.planes[i], call.samplers[i] = {gfx::Filter::Linear, gfx::Wrap::Clamp, 0};
    const gfx::Mat4 proj = gfx::Mat4::ortho2D(0, kScreenW, 0, kScreenH);
    call.uniforms[0] = {proj.m, sizeof proj.m};
    dev.draw(call);
    ++shown_;
    return true;
}

#else  // !GD09_VIDEO: built without FFmpeg

struct WmvPlayer::Impl {};

void setMovieOverlay(std::function<void()>) {}
void setMovieTick(std::function<int()>) {}

WmvPlayer::WmvPlayer() = default;
WmvPlayer::~WmvPlayer() = default;

bool WmvPlayer::available() {
    static const bool logged = (SDL_Log("video: this build has no video support (built without FFmpeg); videos are skipped"), true);
    (void)logged;
    return false;
}

bool WmvPlayer::open(const GameData&, const std::string&, std::string& error) {
    available();
    error = "no video support in this build";
    return false;
}

WmvPlayer::Result WmvPlayer::play(Canvas&, Mixer&, Input&) { return Result::Unavailable; }

int WmvPlayer::dumpFrames(int, std::FILE*) { return -1; }
long long WmvPlayer::frameCount() const { return -1; }
bool WmvPlayer::hasSound() const { return false; }
struct MenuMovie::Gl {};
MenuMovie::MenuMovie() = default;
MenuMovie::~MenuMovie() = default;
void MenuMovie::close() {}
bool MenuMovie::open(const GameData&, const std::string&, std::string& error) {
    error = "built without video support";
    return false;
}
bool MenuMovie::draw(Canvas&) { return false; }
uint32_t MenuMovie::texture(Canvas&) { return 0; }
bool MenuMovie::advance(void*) { return false; }

#endif  // GD09_VIDEO

WmvPlayer::Result playMovie(const GameData& data, const std::string& name, Canvas& canvas, Mixer& mixer, Input& input) {
    if (const char* skip = SDL_getenv("GD09_SKIP_MOVIES"); skip && *skip && *skip != '0') {
        SDL_Log("video %s: skipped (GD09_SKIP_MOVIES)", name.c_str());
        return WmvPlayer::Result::Unavailable;
    }
    if (!WmvPlayer::available()) {
        SDL_Log("video %s: skipped (no video support)", name.c_str());
        return WmvPlayer::Result::Unavailable;
    }
    WmvPlayer player;
    std::string error;
    if (!player.open(data, "videos/" + name, error)) {
        SDL_Log("video %s: cannot play: %s", name.c_str(), error.c_str());
        return WmvPlayer::Result::Failed;
    }
    return player.play(canvas, mixer, input);
}

int runPlayMovie(const std::string& dataPath, const std::string& name) {
    std::unique_ptr<GameData> data;
    try {
        data = std::make_unique<GameData>(dataPath);
    } catch (const std::exception& ex) {
        std::fprintf(stderr, "%s: %s\n", app::kProgram, ex.what());
        return 2;
    }

    // Decode only (no window): the pictures' planes for comparisons.
    if (const char* dump = SDL_getenv("GD09_MOVIE_DUMP")) {
        const char* n = SDL_getenv("GD09_MOVIE_FRAMES");
        const int frames = n ? std::atoi(n) : 120;
        WmvPlayer player;
        std::string error;
        if (!player.open(*data, "videos/" + name, error)) {
            std::fprintf(stderr, "%s: videos/%s: %s\n", app::kProgram, name.c_str(), error.c_str());
            return 1;
        }
        std::FILE* out = std::fopen(dump, "wb");
        if (!out) {
            std::fprintf(stderr, "%s: cannot write %s\n", app::kProgram, dump);
            return 1;
        }
        const uint64_t t0 = SDL_GetTicksNS();
        const int done = player.dumpFrames(frames, out);
        std::fclose(out);
        std::printf("decoded %d pictures of videos/%s into %s (%.0f ms)\n", done, name.c_str(), dump, double(SDL_GetTicksNS() - t0) / 1e6);
        return done == frames ? 0 : 1;
    }

    Input::prepareSdl();
    if (!SDL_Init(SDL_INIT_VIDEO | SDL_INIT_AUDIO | SDL_INIT_GAMEPAD)) {
        std::fprintf(stderr, "%s: cannot start SDL: %s\n", app::kProgram, SDL_GetError());
        return 2;
    }
    SDL_Window* window = SDL_CreateWindow(app::kWindowTitle, int(kScreenW), int(kScreenH), SDL_WINDOW_RESIZABLE | gfx::prepareWindowFor(gfx::rendererBackend()));
    int code = 2;
    {
        Canvas canvas;
        Mixer mixer;
        Input input;
        std::string error;
        if (!window || !canvas.init(window, error)) {
            std::fprintf(stderr, "%s: cannot open the window: %s\n", app::kProgram, window ? error.c_str() : SDL_GetError());
        } else if (!mixer.open(error)) {
            std::fprintf(stderr, "%s: cannot open the audio device: %s\n", app::kProgram, error.c_str());
        } else {
            const WmvPlayer::Result r = playMovie(*data, name, canvas, mixer, input);
            code = r == WmvPlayer::Result::Failed || r == WmvPlayer::Result::Unavailable ? 1 : 0;
        }
        input.close();
        mixer.close();
        canvas.shutdown();
    }
    if (window) SDL_DestroyWindow(window);
    SDL_Quit();
    return code;
}
