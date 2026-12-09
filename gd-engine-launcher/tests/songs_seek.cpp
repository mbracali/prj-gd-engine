// SPDX-License-Identifier: LicenseRef-GDE-PolyForm-NC-1.0.0-plus-terms
// Guitar Dream Engine, https://github.com/mbracali/prj-gd-engine. See LICENSE and LICENSE-ADDITIONAL-TERMS.md.
//
// The song player's seek (W12F-22, issue #161), module side: loads a game
// module, plays one of its songs through GdSongs and checks that
// seek_song(frame) lands on `frame`: the audio read after a seek must be the
// audio a straight read from the start gives at that frame.
//
//   songs_seek <module.so> <disc image> [song index]
//
// Reference: play_song, then read_song straight through, keeping two 2 s
// windows, at 15% (B) and at 45% (A) of the song. Test: play_song, read 1 s,
// seek_song(A) and read 2 s (a forward seek), then seek_song(B) and read 2 s
// (a backward seek). Per window it prints
//   lag   the shift (frames, -1024 .. 1024) at which the seeked audio best
//         matches the reference: 0 = it landed on the frame
//   err   the RMS of (seeked - reference) / the RMS of the reference, past the
//         first 4096 frames (an XMA decoder starting at a packet warms up)
//   ms    how long seek_song took
// PASS when both windows have lag 0, err < 0.02 and the reference is not
// silence. Exit status 0 on PASS.
#include <dlfcn.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>

#include "gd_host.h"

namespace {

void logLine(void*, const char* line) { std::fprintf(stderr, "  module: %s\n", line); }

// Reads `frames` frames (fewer at the song's end) into `out` (interleaved stereo).
std::vector<float> readFrames(const GdSongs* api, int frames, int& rate) {
    std::vector<float> out;
    std::vector<float> chunk(size_t(8192) * 2);
    while (int(out.size() / 2) < frames) {
        const int want = std::min(8192, frames - int(out.size() / 2));
        const int n = api->read_song(api->self, chunk.data(), want, &rate);
        if (n <= 0) break;
        out.insert(out.end(), chunk.begin(), chunk.begin() + n * 2);
    }
    return out;
}

struct Score {
    int lag = 99999;
    double err = 1e9, refRms = 0;
};

Score compare(const std::vector<float>& ref, const std::vector<float>& got) {
    Score s;
    const int n = int(std::min(ref.size(), got.size()) / 2);
    constexpr int kWarm = 4096, kMaxLag = 1024;
    if (n < kWarm + 2 * kMaxLag + 4096) return s;
    // The best lag on a mono mix of a window in the middle.
    auto mono = [](const std::vector<float>& v, int i) { return v[size_t(i) * 2] + v[size_t(i) * 2 + 1]; };
    const int w0 = kWarm + kMaxLag, w1 = n - kMaxLag;
    double best = -1e30;
    for (int lag = -kMaxLag; lag <= kMaxLag; ++lag) {
        double c = 0, eg = 0;
        for (int i = w0; i < w1; ++i) {
            const double g = mono(got, i + lag);
            c += double(mono(ref, i)) * g;
            eg += g * g;
        }
        const double ncc = eg > 0 ? c / std::sqrt(eg) : -1e30;
        if (ncc > best) best = ncc, s.lag = lag;
    }
    double e = 0, r = 0;
    for (int i = kWarm * 2; i < n * 2; ++i) {
        const double d = double(got[size_t(i)]) - double(ref[size_t(i)]);
        e += d * d;
        r += double(ref[size_t(i)]) * double(ref[size_t(i)]);
    }
    const double cnt = double(n * 2 - kWarm * 2);
    s.refRms = std::sqrt(r / cnt);
    s.err = s.refRms > 0 ? std::sqrt(e / cnt) / s.refRms : 1e9;
    return s;
}

}  // namespace

int main(int argc, char** argv) {
    if (argc < 3) {
        std::fprintf(stderr, "usage: songs_seek <module.so> <disc image> [song index]\n");
        return 2;
    }
    const int songIndex = argc > 3 ? std::atoi(argv[3]) : 0;
    void* lib = dlopen(argv[1], RTLD_NOW | RTLD_LOCAL);
    if (!lib) {
        std::fprintf(stderr, "cannot load %s: %s\n", argv[1], dlerror());
        return 2;
    }
    auto entry = reinterpret_cast<GdGameSongsFn>(dlsym(lib, GD_GAME_SONGS_SYMBOL));
    if (!entry) {
        std::fprintf(stderr, "no %s in %s\n", GD_GAME_SONGS_SYMBOL, argv[1]);
        return 2;
    }
    const char* gargv[] = {"songs_seek", argv[2]};
    GdHost host{};
    host.abi_version = GD_HOST_ABI_VERSION;
    host.size = sizeof(GdHost);
    host.argc = 2;
    host.argv = gargv;
    host.launcher_version = "0.0.0";
    host.game_id = "songs_seek";
    host.game_dir = "./";
    host.save_dir = "./";
    host.log = logLine;
    const GdSongs* api = entry(&host);
    if (!api || !GD_SONGS_HAS(api, play_song) || !GD_SONGS_HAS(api, read_song) || !GD_SONGS_HAS(api, song_frames)) {
        std::fprintf(stderr, "the module's songs did not open (or cannot stream)\n");
        return 2;
    }
    if (!GD_SONGS_HAS(api, seek_song)) {
        std::printf("FAIL no seek_song in the module\n");
        return 1;
    }
    GdSong info{};
    if (api->song(api->self, songIndex, &info) != 0) {
        std::fprintf(stderr, "no song %d (%d songs)\n", songIndex, api->song_count(api->self));
        return 2;
    }
    if (api->play_song(api->self, songIndex) != 0) {
        std::fprintf(stderr, "song %d does not play\n", songIndex);
        return 2;
    }
    const int total = api->song_frames(api->self);
    int rate = 0;
    std::vector<float> first = readFrames(api, 4096, rate);
    if (total <= 0 || rate <= 0) {
        std::fprintf(stderr, "song %d: no length (%d) or rate (%d)\n", songIndex, total, rate);
        return 2;
    }
    const int win = rate * 2;
    const int b = int(double(total) * 0.15), a = int(double(total) * 0.45);
    std::printf("song %d \"%s\": %d frames at %d Hz (%.1f s); A = %d (%.3f s), B = %d (%.3f s)\n", songIndex,
                info.title ? info.title : "", total, rate, double(total) / rate, a, double(a) / rate, b, double(b) / rate);

    // The reference: straight through from the start.
    readFrames(api, b - int(first.size() / 2), rate);
    const std::vector<float> refB = readFrames(api, win, rate);
    readFrames(api, a - b - win, rate);
    const std::vector<float> refA = readFrames(api, win, rate);

    // The test: a forward seek a second in, then a backward one.
    if (api->play_song(api->self, songIndex) != 0) return 2;
    readFrames(api, rate, rate);
    auto seekTo = [&](int frame, double& ms) {
        const auto t0 = std::chrono::steady_clock::now();
        const int r = api->seek_song(api->self, frame);
        ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
        return r;
    };
    double msA = 0, msB = 0;
    const int ra = seekTo(a, msA);
    const std::vector<float> gotA = readFrames(api, win, rate);
    const int rb = seekTo(b, msB);
    const std::vector<float> gotB = readFrames(api, win, rate);
    if (GD_SONGS_HAS(api, stop_song)) api->stop_song(api->self);

    const Score sa = compare(refA, gotA), sb = compare(refB, gotB);
    auto ok = [](int r, const Score& s) { return r == 0 && s.lag == 0 && s.err < 0.02 && s.refRms > 1e-4; };
    std::printf("forward  seek to A: ret %d  lag %d  err %.5f  ref rms %.4f  %.0f ms  %s\n", ra, sa.lag, sa.err, sa.refRms, msA,
                ok(ra, sa) ? "ok" : "BAD");
    std::printf("backward seek to B: ret %d  lag %d  err %.5f  ref rms %.4f  %.0f ms  %s\n", rb, sb.lag, sb.err, sb.refRms, msB,
                ok(rb, sb) ? "ok" : "BAD");
    const bool pass = ok(ra, sa) && ok(rb, sb);
    std::printf("%s\n", pass ? "PASS" : "FAIL");
    api->close(api->self);
    std::fflush(stdout);
    std::_Exit(pass ? 0 : 1);  // the module's statics may not unload cleanly; the verdict is out
}
