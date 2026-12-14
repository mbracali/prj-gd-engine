// SPDX-License-Identifier: LicenseRef-GDE-PolyForm-NC-1.0.0-plus-terms
// Guitar Dream Engine, https://github.com/mbracali/prj-gd-engine. See LICENSE and LICENSE-ADDITIONAL-TERMS.md.
// The Custom Songs overlay (additive songs, wave 2): a native page (PortDraw,
// the same look as Enhanced / GAMEPADS) opened with the yellow fret on the
// quick-play setlist. It lists the shared games' songs as collapsible folders
// (one per source game); selecting a song hands it to App, which plays it
// through GH3's normal song path (ui/song_screen.h branches on SongInfo::
// foreign()). GH3's scripts are paused while it is open, like the other port
// pages.
#include <algorithm>
#include <string>
#include <vector>

#include "data/qbkey.h"
#include "game/song_db.h"
#include "render/canvas.h"  // kScreenW / kScreenH
#include "ui/front_end.h"
#include "ui/list_scroll.h"
#include "ui/port_draw.h"
#include "ui/port_screens.h"

namespace {

using Color = PortDraw::Color;

class CustomSongsScreen : public PortScreen {
public:
    explicit CustomSongsScreen(PortContext& ctx) : ctx_(ctx) {}

    void enter() override {
        build();
        focus_ = 0;  // every folder starts collapsed, so land on the first folder header
        scroll_.reset();
        // Stop GH3's set-list song preview (setlist_songpreview_monitor plays
        // <song>_preview on the Music_Setlist buss). The overlay pauses GH3's
        // scripts but not the audio, so the hovered GH3 song's preview keeps
        // sounding under the overlay (owner: "the preview of the original list
        // keeps playing in the background"); only one preview may play at once.
        // Stop the buss directly: GH3's own QB *script* SongUnLoadFSB shadows
        // the port's native of that name (vm.run runs the script, which only
        // unloads the bank and never silences the voice), so running it does
        // nothing here. The set-list's monitor resumes and replays the preview
        // when the overlay closes (current_setlist_songpreview is untouched).
        ctx_.fe.sfx.stopBuss(qbkey::key("Music_Setlist"));
        hovered_ = 0, hoverMs_ = 0, previewing_ = false;
    }

    void exit() override {
        if (ctx_.stopPreview) ctx_.stopPreview();  // no preview once the overlay is gone
    }

    // Preview the hovered foreign song once the focus has settled (a short
    // debounce so arrowing through the list does not thrash the mixer); a
    // folder header stops any preview.
    void update(double dtMs) override {
        // The focus row in view (unless the wheel or the bar moved the view),
        // at once as before (no easing).
        scroll_.update(focus_, kRow, int(rows_.size()), kListBottom - kListTop, 1e9f);
        uint32_t want = 0;
        if (!rows_.empty()) {
            const Row& r = rows_[size_t(focus_)];
            if (!r.isFolder) want = folders_[size_t(r.folder)].songs[size_t(r.song)]->checksum;
        }
        if (want != hovered_) {
            hovered_ = want, hoverMs_ = 0, previewing_ = false;
            if (want == 0 && ctx_.stopPreview) ctx_.stopPreview();
        } else if (want != 0 && !previewing_) {
            hoverMs_ += dtMs;
            if (hoverMs_ >= 350) {
                previewing_ = true;
                if (ctx_.previewForeign) ctx_.previewForeign(want);
            }
        }
    }

    bool button(PortButton b) override {
        if (rows_.empty()) {
            if (b == PortButton::Back) return false;
            return true;
        }
        if (b != PortButton::Back) scroll_.follow();  // a button brings the view back to the focus
        switch (b) {
        case PortButton::Up: move(-1); return true;
        case PortButton::Down: move(1); return true;
        case PortButton::Left:   // collapse the folder the focus is in
        case PortButton::Right: {
            const int f = rows_[size_t(focus_)].folder;
            const bool wantOpen = b == PortButton::Right;
            if (folders_[size_t(f)].open != wantOpen) {
                folders_[size_t(f)].open = wantOpen;
                rebuildRows(f);
                ctx_.sound("toggle");
            }
            return true;
        }
        case PortButton::Select: return select(), true;
        case PortButton::Back: return false;  // PortScreens closes the overlay
        }
        return true;
    }

    bool mouse(float x, float y, bool click) override {
        const float view = kListBottom - kListTop;
        // The scrollbar (W12F-12): a press takes the thumb (on the track it
        // jumps there), moves drag it until the left button is let go.
        if (scroll_.dragging) {
            if (click) scroll_.release();  // a press without its release seen (the window lost it)
            else return scroll_.drag(y, kListTop, kRow, int(rows_.size()), view), true;
        }
        if (click && scroll_.press(x, y, kBarX, kBarX + 8, kListTop, kRow, int(rows_.size()), view)) return true;
        if (x > kBarX - 4 || y < kListTop || y >= kListBottom) return false;
        for (size_t i = 0; i < rows_.size(); ++i) {
            const float cy = rowY(int(i));
            if (cy - kRow * 0.5f < kListTop - 1 || cy + kRow * 0.5f > kListBottom + 1) continue;  // drawn rows only
            if (y >= cy - kRow * 0.5f && y < cy + kRow * 0.5f) {
                if (int(i) != focus_) focus_ = int(i), ctx_.sound("toggle");
                if (click) select();
                return true;
            }
        }
        return false;
    }
    // The wheel scrolls the list ListScroll::kWheelRows rows; the focus (and
    // so the song preview) stays where it is (W12F-12).
    bool wheel(int dir) override {
        if (!rows_.empty()) scroll_.wheel(dir, kRow, int(rows_.size()), kListBottom - kListTop);
        return true;
    }
    void mouseUp() override { scroll_.release(); }
    bool mouseCaptured() const override { return scroll_.dragging; }
    bool listScroll(float& offset, float& most, int& focus) const override {
        offset = scroll_.target, most = ListScroll::maxOf(float(rows_.size()) * kRow, kListBottom - kListTop), focus = focus_;
        return true;
    }

    void draw(PortDraw& d) override {
        if (!d.hasBackdrop()) d.quad(0, 0, kScreenW, kScreenH, {0, 0, 0, 1});
        d.quad(kBoxX0, kBoxY0, kBoxX1, kBoxY1, PortDraw::kBox);
        d.frame(kBoxX0, kBoxY0, kBoxX1, kBoxY1, 2, PortDraw::kTitle);
        d.text("CUSTOM SONGS", kListX0, 44, 56, PortDraw::kTitle, 0x11, true);
        d.text("Songs from your other installed games \xe2\x80\x94 yellow fret on the setlist", kListX0, 108, 20,
               PortDraw::kDim, 0x11);
        if (rows_.empty()) {
            d.text("No shared discs. Add them in the launcher's Additive Music tool.", kListX0, 300, 24, PortDraw::kDim,
                   0x11);
            return;
        }
        for (size_t i = 0; i < rows_.size(); ++i) {
            const float cy = rowY(int(i));
            // Whole rows only: a row scrolled part way out (the wheel, the
            // bar) would draw over the subtitle or past the box.
            if (cy - kRow * 0.5f < kListTop - 1 || cy + kRow * 0.5f > kListBottom + 1) continue;
            const Row& r = rows_[size_t(i)];
            const bool focused = int(i) == focus_;
            if (focused) d.quad(kListX0 - 8, cy - kRow * 0.5f, kBoxX1 - 24, cy + kRow * 0.5f, PortDraw::kFocusBar);
            if (r.isFolder) {
                const Folder& f = folders_[size_t(r.folder)];
                const Color fc = focused ? PortDraw::kFocused : PortDraw::kGold;
                d.arrow(kListX0 + 6, cy, !f.open, fc);  // up when collapsed, down when open
                d.text(f.label + "  (" + std::to_string(int(f.songs.size())) + ")", kListX0 + 28, cy + 1, 28, fc, 0x21,
                       true);
            } else {
                const SongInfo* s = folders_[size_t(r.folder)].songs[size_t(r.song)];
                const Color c = focused ? PortDraw::kFocused : PortDraw::kNormal;
                d.text(d.fit(s->title.empty() ? s->name : s->title, 22, 520), kListX0 + 48, cy + 1, 22, c, 0x21);
                if (!s->artist.empty())
                    d.text(d.fit(s->artist, 18, 300), kBoxX1 - 320, cy + 1, 18, PortDraw::kDim, 0x21);
            }
        }
        // The scrollbar (W12F-12; gd01-gd03's): its track, and its thumb when the list is longer than the view.
        const float view = kListBottom - kListTop, content = float(rows_.size()) * kRow;
        d.quad(kBarX, kListTop, kBarX + 8, kListBottom, {1, 1, 1, 0.06f});
        if (content > view) {
            const float th = ListScroll::thumbH(content, view), ty = scroll_.thumbY(kListTop, content, view);
            d.quad(kBarX, ty, kBarX + 8, ty + th, {0.8f, 0.72f, 0.5f, 0.6f});
        }
    }

private:
    static constexpr float kListX0 = 96, kListTop = 150, kListBottom = 640, kRow = 34;
    static constexpr float kBarX = 1206;  // the scrollbar (8 wide), right of the focus bar
    static constexpr float kBoxX0 = 56, kBoxY0 = 22, kBoxX1 = 1224, kBoxY1 = 672;

    struct Folder {
        std::string label;
        int order = 99;  // the source game's canonical id ordinal (SongInfo::foreignOrder)
        std::vector<const SongInfo*> songs;
        bool open = false;  // the custom-song folders start collapsed (owner: show all lists collapsed)
    };
    struct Row {
        bool isFolder = false;
        int folder = 0;
        int song = 0;
    };

    void build() {
        folders_.clear();
        std::vector<const SongInfo*> all = ctx_.foreignSongs ? ctx_.foreignSongs() : std::vector<const SongInfo*>{};
        for (const SongInfo* s : all) {
            const std::string& label = s->foreignLabel.empty() ? std::string("Other game") : s->foreignLabel;
            Folder* f = nullptr;
            for (Folder& g : folders_)
                if (g.label == label) { f = &g; break; }
            if (!f) {
                folders_.push_back({label, s->foreignOrder, {}, false});
                f = &folders_.back();
            }
            f->songs.push_back(s);
        }
        // List the source games in canonical launch order (gd-game id ascending:
        // GH1, GH2, Rocks the 80s, Rock Band), not disc-scan order (wave-2 rule 1).
        std::sort(folders_.begin(), folders_.end(), [](const Folder& a, const Folder& b) {
            return a.order != b.order ? a.order < b.order : a.label < b.label;
        });
        for (Folder& f : folders_)
            std::sort(f.songs.begin(), f.songs.end(), [](const SongInfo* a, const SongInfo* b) {
                return (a->title.empty() ? a->name : a->title) < (b->title.empty() ? b->name : b->title);
            });
        rebuildRows(-1);
    }

    void rebuildRows(int keepFolder) {
        rows_.clear();
        for (int fi = 0; fi < int(folders_.size()); ++fi) {
            rows_.push_back({true, fi, 0});
            if (folders_[size_t(fi)].open)
                for (int si = 0; si < int(folders_[size_t(fi)].songs.size()); ++si) rows_.push_back({false, fi, si});
        }
        // Keep the focus on the (just toggled) folder header.
        if (keepFolder >= 0)
            for (size_t i = 0; i < rows_.size(); ++i)
                if (rows_[i].isFolder && rows_[i].folder == keepFolder) { focus_ = int(i); break; }
        focus_ = std::clamp(focus_, 0, int(rows_.size()) - 1);
    }

    void move(int dir) {
        focus_ = std::clamp(focus_ + dir, 0, int(rows_.size()) - 1);
        ctx_.sound("toggle");
    }

    void select() {
        const Row& r = rows_[size_t(focus_)];
        if (r.isFolder) {
            folders_[size_t(r.folder)].open = !folders_[size_t(r.folder)].open;
            rebuildRows(r.folder);
            ctx_.sound("toggle");
            return;
        }
        const SongInfo* s = folders_[size_t(r.folder)].songs[size_t(r.song)];
        ctx_.sound("select");
        if (ctx_.startForeign) ctx_.startForeign(s->checksum);  // App plays it and closes the overlay
    }

    float rowY(int i) const { return kListTop + (float(i) + 0.5f) * kRow - scroll_.pos; }

    PortContext& ctx_;
    std::vector<Folder> folders_;
    std::vector<Row> rows_;
    int focus_ = 0;
    ListScroll scroll_;  // the list's offset: the focus row's, the wheel's or the dragged bar's
    uint32_t hovered_ = 0;    // the focused song's checksum for the preview debounce (0: a folder header)
    double hoverMs_ = 0;      // how long the focus has rested on `hovered_`
    bool previewing_ = false; // the preview for `hovered_` has been asked for
};

}  // namespace

std::unique_ptr<PortScreen> makeCustomSongsScreen(PortContext& ctx) { return std::make_unique<CustomSongsScreen>(ctx); }
