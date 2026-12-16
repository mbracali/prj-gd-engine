// SPDX-License-Identifier: LicenseRef-GDE-PolyForm-NC-1.0.0-plus-terms
// Guitar Dream Engine, https://github.com/mbracali/prj-gd-engine. See LICENSE and LICENSE-ADDITIONAL-TERMS.md.
#pragma once
// The menu jukebox: plays the library's songs (every stem mixed) in random
// order through a gd::core::audio::Output (the "audio_backend" setting, else
// the first one available). A decode thread reads the disc, mixes and
// resamples into a ring buffer; the audio callback only copies from it and
// applies the fades (~0.4 s on start, skip, pause). Nothing here blocks the
// UI thread: every call only posts a request to the decode thread.
#include <memory>
#include <string>

namespace gd00 {

class MusicPlayer {
public:
    static MusicPlayer& get();

    // Opens the device and starts the decode thread (idempotent; the
    // device opens on the decode thread). stop() fades nothing: it closes.
    void start();
    void stop();

    void play(const std::string& songKey);  // fades over to this song
    void next();                            // a random song (shuffle bag)
    void previous();                        // the previous song, or restart past 3 s
    void togglePause();
    void setPaused(bool paused);
    void setVolume(float v);  // 0..1 (default 0.8)

    bool paused() const;
    bool loading() const;            // opening a song
    std::string currentSong() const; // SongInfo::key, "" when none
    double elapsed() const;          // seconds into the current song
    double duration() const;         // 0 when unknown
    float level() const;             // 0..1, the output's recent loudness (meters)

    struct Impl;

private:
    std::shared_ptr<Impl> impl_;
    Impl& impl();
};

}  // namespace gd00
