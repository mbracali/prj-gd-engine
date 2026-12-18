// SPDX-License-Identifier: LicenseRef-GDE-PolyForm-NC-1.0.0-plus-terms
// Guitar Dream Engine, https://github.com/mbracali/prj-gd-engine. See LICENSE and LICENSE-ADDITIONAL-TERMS.md.
#pragma once
// The main menu's parts, each in its own files, composed by ui/main_menu.cpp:
//
//   Background    ui/background.cpp    the scrolling album-cover wall (background layer)
//   NewsWidget    ui/news_widget.cpp   3 latest "the-jam" discussions
//   MusicWidget   ui/music_widget.cpp  the jukebox (random songs, all stems)
//
// Rect: the canvas rectangle the main menu gives a widget (it may animate).
// A widget handles the mouse itself (app.pointer(); hover, clicks inside its
// rect) and the actions the main menu forwards to it.
#include <functional>
#include <memory>
#include <string>
#include <vector>

#include "app/input.h"
#include "render/gfx.h"

namespace gd00 {

class App;

struct Rect {
    float x = 0, y = 0, w = 0, h = 0;
    bool contains(float px, float py) const { return px >= x && px <= x + w && py >= y && py <= y + h; }
};

class Background {
public:
    static std::unique_ptr<Background> create(App& app);
    virtual ~Background() = default;
    virtual void update(App& app, float dt) = 0;
    virtual void prepare(App& app) = 0;  // texture uploads (outside layers)
    virtual void draw(Gfx& g) = 0;       // into the background layer (the whole canvas)
};

class NewsWidget {
public:
    static std::unique_ptr<NewsWidget> create(App& app);
    virtual ~NewsWidget() = default;
    virtual void update(App& app, float dt, const Rect& r) = 0;
    virtual void draw(Gfx& g, const Rect& r, float alpha) = 0;
};

class MusicWidget {
public:
    static std::unique_ptr<MusicWidget> create(App& app);
    virtual ~MusicWidget() = default;
    virtual void update(App& app, float dt, const Rect& r) = 0;
    virtual void prepare(App& app) = 0;
    virtual void draw(Gfx& g, const Rect& r, float alpha) = 0;
    // Gamepad / keyboard shortcuts forwarded by the main menu.
    virtual void togglePlay() = 0;
    virtual void next() = 0;
    virtual void previous() = 0;
    // The song playing (SongInfo::key), empty when none.
    virtual std::string currentSong() const = 0;
    // Called when the player clicks "Go to Quickplay!": the main menu opens
    // Quickplay with this song selected.
    std::function<void(const std::string& songKey)> onGoToQuickplay;
};

// Career: the chosen band's card (ui/band_panel.cpp), in the News & Updates
// place while the band's menu is open (same size). Basic info for now.
struct CareerBand;
class BandPanel {
public:
    static std::unique_ptr<BandPanel> create(App& app);
    virtual ~BandPanel() = default;
    virtual void update(App& app, float dt, const Rect& r, const CareerBand* band) = 0;
    virtual void draw(Gfx& g, const Rect& r, float alpha) = 0;
};

// The Volume Mix panel (ui/volume_mix.cpp): a compact modal with the
// settings' Volume Mix rows (MASTER and the not-yet-built mix rows), opened
// from the pause menu; the same values as Options > Volume Mix.
std::unique_ptr<class Screen> makeVolumeMixScreen(App& app);

// Options > Graphics (the Enhanced menu), ui/enhanced_screen.cpp.
std::unique_ptr<class Screen> makeEnhancedScreen(App& app);

// Gamepads > Configure / Test (ui/gamepads_screen.cpp): the player slots,
// INPUTS MAPPING and the live test view, on the instrument pictures.
std::unique_ptr<class Screen> makeGamepadsScreen(App& app, bool test);

// The song list (ui/song_list.cpp): the library's songs grouped by the disc
// they come from, used wherever the game asks for a song (Quickplay now;
// career, setlists later), each with its own filter and title.
struct SongInfo;
struct SongListOptions {
    std::string title = "QUICKPLAY";
    std::string subtitle;                          // a line under the title
    std::function<bool(const SongInfo&)> filter;  // empty: every song
    std::string selectKey;                         // the song selected first (SongInfo::key)
    // The player picked a song (CONFIRM): usually pushes the next screen.
    std::function<void(App&, const SongInfo&)> onPick;
    // The player built a setlist (GREEN held on songs) and picked it. Empty:
    // the play setup opens with the setlist (makePlaySetupScreen).
    std::function<void(App&, const std::vector<SongInfo>&)> onPickSetlist;
};
std::unique_ptr<class Screen> makeSongListScreen(App& app, SongListOptions opt);

// Before a song (ui/play_setup.cpp): every player's part, controller and
// difficulty, READY, then the song itself (ui/gameplay_screen.cpp). A
// setlist plays its songs in turn (PlaySession::onDone).
std::unique_ptr<class Screen> makePlaySetupScreen(App& app, const SongInfo& song);
std::unique_ptr<class Screen> makePlaySetupScreen(App& app, std::vector<SongInfo> setlist);
// The song list's big cover as a song is picked (canvas rect): the play
// setup flies that cover from there into its own place (once, for that song).
void setPickedCover(const std::string& songKey, const Rect& from);

}  // namespace gd00
