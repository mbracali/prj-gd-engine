// SPDX-License-Identifier: LicenseRef-GDE-PolyForm-NC-1.0.0-plus-terms
// Guitar Dream Engine, https://github.com/mbracali/prj-gd-engine. See LICENSE and LICENSE-ADDITIONAL-TERMS.md.
#pragma once
// Gameplay audio: one song's stems (SongLibrary::openStems) on its own
// output, and the song clock the highway and the rules run on.
//
// A decode thread reads the disc, resamples to the device rate and fills a
// ring; the audio callback only copies from it and counts the frames it
// hands out. time() is that count (minus the lead-in and the output's
// latency) smoothed with the wall clock between callbacks, so it never jumps
// and it stops when the audio stops (an underrun or a pause). Past the
// song's last frame the output plays silence, so the clock runs on (the
// chart may end after the audio). The output follows the MASTER volume
// (audio/master_volume.h).
#include <memory>
#include <string>

#include "songs/library.h"

namespace gd00 {

class SongPlayer {
public:
    SongPlayer();
    ~SongPlayer();
    SongPlayer(const SongPlayer&) = delete;
    SongPlayer& operator=(const SongPlayer&) = delete;

    // Starts playing `stems` after `leadIn` seconds of silence (the song's
    // time is negative until then). nullptr stems: a silent clock (charts
    // without audio still play).
    bool start(std::unique_ptr<SongStems> stems, double leadIn, std::string& error);
    void stop();
    // From the top again (the same stems, rewound), after `leadIn` seconds.
    bool restart(double leadIn, std::string& error);

    void setPaused(bool paused);
    bool paused() const;
    double time() const;      // song seconds
    double duration() const;  // the audio's length, 0 when unknown
    bool ended() const;       // every frame of the song played

    // Dev aid (GD00_PLAY_SEEK): the next start / restart begins this many
    // seconds into the song (after the lead-in).
    void setStartOffset(double seconds);

    void setPartGain(Part p, float gain);
    // The whammy: the part's stem bent by `semitones` (<= 0; 0 = none), gliding.
    void setPartBend(Part p, float semitones);
    void setVolume(float v);  // 0..1

    struct Impl;

private:
    std::shared_ptr<Impl> impl_;
};

}  // namespace gd00
