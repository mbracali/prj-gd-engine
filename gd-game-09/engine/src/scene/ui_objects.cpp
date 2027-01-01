// SPDX-License-Identifier: LicenseRef-GDE-PolyForm-NC-1.0.0-plus-terms
// Guitar Dream Engine, https://github.com/mbracali/prj-gd-engine. See LICENSE and LICENSE-ADDITIONAL-TERMS.md.
#include "scene/ui_objects.h"

#include <cstring>
#include <functional>
#include <map>
#include <stdexcept>

namespace scene {

namespace {

// Little-endian reads at a position of one record.
class Rd {
public:
    Rd(const Bytes& b, size_t& pos) : b_(b), p_(pos) {}
    uint32_t u32() {
        need(4);
        uint32_t v = miloU32(&b_[p_]);
        p_ += 4;
        return v;
    }
    int32_t i32() { return int32_t(u32()); }
    float f() {
        uint32_t u = u32();
        float v;
        std::memcpy(&v, &u, 4);
        return v;
    }
    bool b() {
        need(1);
        return b_[p_++] != 0;
    }
    std::string str() {
        uint32_t n = u32();
        need(n);
        std::string s(reinterpret_cast<const char*>(b_.data() + p_), n);
        p_ += n;
        return s;
    }
    template <size_t N> void fs(std::array<float, N>& a) {
        for (float& v : a) v = f();
    }
    ObjectHeader header() { return readObjectHeaderAt(b_, p_); }
    void trans(Trans& t) { readTransAt(b_, p_, t); }
    void draw(Draw& d) { readDrawAt(b_, p_, d); }
    void skipRest() { p_ = b_.size(); }

private:
    void need(size_t n) const {
        if (n > b_.size() || p_ > b_.size() - n) throw std::runtime_error("record ends early");
    }
    const Bytes& b_;
    size_t& p_;
};

[[noreturn]] void bad(const std::string& what) { throw std::runtime_error(what); }

uint32_t version(Rd& r, const char* cls, uint32_t lo, uint32_t hi) {
    uint32_t v = r.u32();
    if (v < lo || v > hi) bad(std::string(cls) + " version " + std::to_string(v) + " (decoder reads " + std::to_string(lo) + ".." + std::to_string(hi) + ")");
    return v;
}
void checkVersion(uint32_t v, const char* cls, uint32_t lo, uint32_t hi) {
    if (v < lo || v > hi) bad(std::string(cls) + " version " + std::to_string(v) + " (decoder reads " + std::to_string(lo) + ".." + std::to_string(hi) + ")");
}

void component(Rd& r, UIComponent& c) {
    c.componentRev = version(r, "UIComponent", 1, 1);  // RB 0x82270C80 [C]
    c.header = r.header();
    r.trans(c.trans);
    r.draw(c.draw);
    if (c.componentRev >= 1) {
        c.navRight = r.str();
        c.navDown = r.str();
    }
}

// UILabel PreLoad RB 0x8226C070 (rev 8) [C]: UIComponent (RB 0x82270C80,
// rev 1), localize, the token or text, then the text fields RB moved from
// GH2's BandLabel into every label: text_size, alignment, caps_mode,
// markup, leading, kerning, italics, fit_type, width, height, fixed_length,
// reserve_lines (names: SyncProperty RB 0x8226D428).
void label(Rd& r, UILabel& l, bool ownVersion = false) {
    // Rock Band 2: rev 12 [C data: 1130 of 1140 surveyed BandLabel /
    // BandButton records end exactly so], see below. The Beatles: Rock Band:
    // rev 16, see label16.
    if (ownVersion) checkVersion(l.labelRev = l.version, "UILabel", 8, 16);
    else l.labelRev = version(r, "UILabel", 8, 16);
    if (l.labelRev != 8 && l.labelRev != 12 && l.labelRev != 16)
        bad("UILabel version " + std::to_string(l.labelRev) + " (decoder reads 8, 12, 16)");
    if (l.labelRev == 16) {
        component(r, l);
        // The Beatles: Rock Band's rev 16 [C data: every BandLabel /
        // BandButton record of the ui/ milos surveyed ends so; names I by
        // their values]: the token and the literal text (no localize flag;
        // a token wins), the icon string, text_size, alignment, caps_mode,
        // markup, leading, kerning, italics, fit_type, width, height,
        // fixed_length, reserve_lines, a u32 [Q], an f32 (alpha [I]) and the
        // UIColor object's name.
        l.textToken = r.str();
        l.text = r.str();
        l.localize = !l.textToken.empty();
        l.icon = r.str();
        BandText& t = l.style;
        t.textSize = r.f();
        t.alignment = r.u32();
        l.capsMode = r.i32();
        t.allCaps = l.capsMode == 2;
        t.capsMode = l.capsMode;  // C13
        l.markup = r.b();
        t.leading = r.f();
        t.kerning = r.f();
        l.italics = r.f();
        t.fitText = r.u32();
        t.width = r.f();
        t.height = r.f();
        t.wrapWidth = t.fitText == 0 ? t.width : 0;
        l.fixedLength = r.i32();
        l.reserveLines = r.i32();
        r.u32();
        l.alpha = r.f();
        l.colorName = r.str();
        return;
    }
    component(r, l);
    l.localize = r.b();
    if (l.localize) l.textToken = r.str();
    else l.text = r.str();
    BandText& t = l.style;
    t.textSize = r.f();
    t.alignment = r.u32();
    l.capsMode = r.i32();
    t.allCaps = l.capsMode == 2;
    t.capsMode = l.capsMode;  // C13
    l.markup = r.b();
    t.leading = r.f();
    t.kerning = r.f();
    l.italics = r.f();
    t.fitText = r.u32();
    t.width = r.f();
    t.height = r.f();
    // fit_type (system/run/config macros.dta): kFitWrap 0 wraps at width;
    // kFitStretched 1 and kFitJust 2 scale the one line to the box, so they
    // never wrap ("PLAYER 1" broke into "PLAYE / R 1" on the slots).
    t.wrapWidth = t.fitText == 0 ? t.width : 0;
    l.fixedLength = r.i32();
    l.reserveLines = r.i32();
    // RB2 rev 12 adds 21 bytes [C data]: u8, four i32, f32; their names are
    // unknown [Q] (usual values 0, 6, 2, 2, 0, 1.0).
    if (l.labelRev >= 12) {
        r.b();
        for (int i = 0; i < 4; ++i) r.i32();
        r.f();
    }
}

// BandTextComp::Load RB 0x823007E0 (rev 1) [C]: the style symbol; with
// "custom_colors" four more 32-bit values.
void textComp(Rd& r, UILabel& l) {
    const uint32_t rev = version(r, "BandTextComp", 1, 2);
    l.textStyle = r.str();
    if (l.textStyle == "custom_colors") {
        if (rev >= 2) {
            // RB2 rev 2 [C data]: a u32 count (5 in every surveyed record),
            // then that many colours; the first four kept in RB's order [Q].
            const uint32_t n = r.u32();
            if (n > 64) bad("BandTextComp: implausible colour count");
            for (uint32_t i = 0; i < n; ++i) {
                const uint32_t c = r.u32();
                if (i < l.customColors.size()) l.customColors[i] = c;
            }
        } else {
            for (auto& c : l.customColors) c = r.u32();
        }
    }
}

void readUILabel(Rd& r, UILabel& o) { label(r, o, true); }


// BandLabel PreLoad RB 0x822FE288 (rev 15) [C]: a UILabel and its text style.
void readBandLabel(Rd& r, BandLabel& o) {
    checkVersion(o.version, "BandLabel", 15, 17);
    if (o.version == 16) bad("BandLabel version 16 (decoder reads 15, 17)");
    label(r, o);
    if (o.version >= 17) {
        // The Beatles: Rock Band's rev 17: no text style; 8 bytes after the
        // label (two u32, 0 in the records surveyed) [C data; meaning Q].
        r.u32(), r.u32();
    } else {
        textComp(r, o);
    }
    o.band = o.style;
}

// BandButton PreLoad RB 0x822D3D48 / PostLoad RB 0x822D5578 (rev 14) [C]:
// UIButton (rev 0 or 1), the label, the text style, the text mesh.
// The Beatles: Rock Band's rev 16: UIButton, the label (rev 16) and nothing
// more [C data: every surveyed record ends so].
void readBandButton(Rd& r, BandButton& o) {
    checkVersion(o.version, "BandButton", 14, 16);
    if (o.version == 15) bad("BandButton version 15 (decoder reads 14, 16)");
    o.buttonRev = version(r, "UIButton", 0, 1);
    label(r, o);
    if (o.version >= 16) {
        o.band = o.style;
        return;
    }
    textComp(r, o);
    o.textMesh = r.str();
    o.band = o.style;
}

void readUIButton(Rd& r, BandButton& o) {
    checkVersion(o.buttonRev = o.version, "UIButton", 0, 1);
    label(r, o);
    o.band = o.style;
}

// UIList PreLoad RB 0x82268680 / PostLoad RB 0x82268EA8 (rev 9) [C]; BandList
// shares it [C: its vtable's Load slots].
void readUIList(Rd& r, UIList& o) {
    // Rock Band 2's BandList rev 14 [C data: all 106 BandList records of the
    // disc's ui/ milos end 51 bytes after the UIComponent]: the RB1 fields
    // in the same order with a float after the spacing, an i32 after the
    // speed and, at the end, a u8, two i32 and a float (the new fields'
    // names unknown). Read as display_num: 12 in song_select.milo's
    // song.lst, 18 in credits.lst; scroll time 0.05 / 0.85 s [I: the names].
    if (o.version == 18) {
        version(r, "UIList", 17, 17);
        component(r, o);
        // The Beatles: Rock Band's BandList rev 18 over UIList rev 17 [C data:
        // every BandList record of the ui/ milos ends so; names I by their
        // values and RB2's rev 14]: display_num, a u8, scroll_time,
        // paginate, the highlight flag, a u8, auto_scroll_pause, the window
        // flag, max slot, an i32 (100 in most), min slot, a u8, three counted
        // name lists (labels, meshes, custom), in / out anim, then
        // BandList's focus and pulse anims.
        o.displayNum = r.i32();
        o.numData = o.displayNum;
        o.circular = r.b();
        o.scrollTime = r.f();
        o.paginate = r.b();
        o.highlightOn = r.b();
        r.b();
        o.autoScrollPause = r.i32();
        o.windowOn = r.b();
        o.maxSlot = r.i32();
        r.i32();
        o.minSlot = r.f();
        r.b();
        for (auto* v : {&o.extLabels, &o.extMeshes, &o.extCustom}) {
            const uint32_t n = r.u32();
            if (n > 256) bad("UIList rev 17: implausible element count");
            for (uint32_t i = 0; i < n; ++i) v->push_back(r.str());
        }
        o.inAnim = r.str();
        o.outAnim = r.str();
        o.focusAnim = r.str();
        o.pulseAnim = r.str();
        return;
    }
    if (o.version == 14) {
        component(r, o);
        o.spacing = r.f();
        o.arrowOffset = r.f();  // rules5 §8.3: arrow_offset (vocalhudtype.lst 5)
        o.gridSpan = r.i32();
        o.arrowShowing = o.gridSpan;  // rules5 §8.3: arrow_showing (1 kListOnlyFocused in the spin lists)
        o.scrollPastMinDisplay = r.b();
        o.scrollPastMaxDisplay = r.b();
        o.speed = r.i32();
        // Audit 3 rules 5 §4.2: fade_offset (challenges.lst 4, every other
        // list 0) [C data: the records; rules5's reading].
        o.fadeOffset = r.i32();
        o.displayNum = r.i32();
        o.numData = o.displayNum;
        r.b();
        o.scrollTime = r.f();
        o.paginate = r.b();
        // Audit 3 rules 5 §3.2 / §1.4: 0 in exactly the lists whose
        // original draws no highlight bar on the selected row (tour_profile
        // lineup.lst / standin.lst, prof.jpg; tour_world_details song.lst,
        // g06), 1 in the lists that show one (song_select song.lst,
        // tour_band_sel band.lst, tour_world_event event.lst,
        // challenges.lst) [C data: the 21 BandList records; I: the name].
        o.highlightOn = r.b();
        r.b();
        o.autoScrollPause = r.i32();
        // C29: the scroll window [I: from the data and the original's song
        // list]. song_select.milo's song.lst (display_num 12) has 1, 6, 100,
        // 1.0 here; the original's song list highlight moves down to the 7th
        // slot (index 6) and then the list scrolls, and going up it stays in
        // the 2nd slot (index 1) until the top (gd09_song_list.md). Lists
        // with the flag off (most) have -1 / 2.0.
        o.windowOn = r.b();
        o.maxSlot = r.i32();
        r.i32();
        o.minSlot = r.f();
        return;
    }
    checkVersion(o.version, "UIList", 9, 9);
    component(r, o);
    // Field meanings [I: from the data: ss_song.lst's 33.0 is the rows'
    // spacing as GH2's first UIList field, its 7 the rows shown]; the
    // order and sizes [C: RB 0x82268680 / 0x82268EA8].
    o.spacing = r.f();
    o.gridSpan = r.i32();
    o.circular = r.i32() != 0;
    o.scrollPastMinDisplay = r.b();
    o.scrollPastMaxDisplay = r.b();
    o.speed = r.i32();
    o.displayNum = r.i32();
    o.numData = o.displayNum;
    r.b();
    o.scrollTime = r.f();
    o.paginate = r.b();
    r.b();
    r.b();
    o.autoScrollPause = r.i32();
}

// BandSwatch Load RB 0x822D27F0 (rev 1) [C]: rev > 0 adds the palette's
// name (a ColorPalette, empty in the creator's skin.lst: the script sets
// it, set_colors), then the UIList (rev 9).
void readBandSwatch(Rd& r, UIList& o) {
    checkVersion(o.version, "BandSwatch", 0, 1);
    if (o.version > 0) r.str();
    // A3-070: Rock Band 2's swatches carry a BandList rev 14 (color_select.milo's
    // color.lst: rev 1, '' palette, then 14) [C data]; before, the decode
    // stopped there and the swatch list stood at the origin with no layout.
    o.version = version(r, "UIList", 9, 14);
    if (o.version != 9 && o.version != 14) bad("BandSwatch's UIList version " + std::to_string(o.version));
    readUIList(r, o);
}

// UIProxy PreLoad RB 0x8225F520 (rev 2) [C]: the UIComponent only.
// Rock Band 2's rev 3 (practice_space.milo's creator.pxy, coop0..3.pxy)
// [C data: the UIComponent, then fields of its own after the draw part]:
// the UIComponent read, the rest left (C26: the practice space's
// characters stood at the origin, the proxies' place unread).
void readUIProxy(Rd& r, UIProxy& o) {
    checkVersion(o.version, "UIProxy", 2, 3);
    component(r, o);
    if (o.version == 3) r.skipRest();
}

// UISlider PreLoad RB 0x82265E00 (rev 1) [C]: UIComponent, vertical.
void readUISlider(Rd& r, BandSlider& o) {
    checkVersion(o.version, "UISlider", 1, 1);
    component(r, o);
    o.vertical = r.b();
}

// BandHighlight PreLoad RB 0x822FED20 (rev 0) [C]: UIComponent.
void readBandHighlight(Rd& r, UIProxy& o) {
    checkVersion(o.version, "BandHighlight", 0, 0);
    component(r, o);
}

template <class T> void readPlain(Rd& r, T& o) {
    checkVersion(o.version, o.cls.c_str(), 0, 0);
    component(r, o);
}

// C10: StarDisplay rev 0 (see ui_objects.h).
void readStarDisplay(Rd& r, StarDisplay& o) {
    checkVersion(o.version, "StarDisplay", 0, 0);
    o.stars = int(r.u32()), o.totalStars = int(r.u32());
    o.forceFraction = r.b();
    component(r, o);
}

// C12: InstrumentDifficultyDisplay rev 0..3 (see ui_objects.h).
void readInstrumentDifficultyDisplay(Rd& r, InstrumentDifficultyDisplay& o) {
    checkVersion(o.version, "InstrumentDifficultyDisplay", 0, 3);
    o.instrumentType = r.str();
    o.difficulty = int(r.u32());
    o.hasPart = r.b();
    if (o.version >= 1) o.colorOverride = r.str();
    if (o.version >= 2) o.numVocalParts = int(r.u32());
    if (o.version >= 3) o.showInstrument = r.b();
    component(r, o);
}

// C31: PlayerDiffIcon rev 0, two u32s (3 and 2 on the disc: Q the
// saved num_players / diff), then UIComponent [C data: tour_profile.milo's
// rating.pdiff].
void readPlayerDiffIcon(Rd& r, PlayerDiffIcon& o) {
    checkVersion(o.version, "PlayerDiffIcon", 0, 0);
    r.u32(), r.u32();
    component(r, o);
}

void readBandSlider(Rd& r, BandSlider& o) {
    checkVersion(o.version, "BandSlider", 2, 2);
    version(r, "UISlider", 0, 0);
    component(r, o);
    o.textToken = r.str();
}

void readBandTextEntry(Rd& r, BandTextEntry& o) {
    checkVersion(o.version, "BandTextEntry", 1, 3);
    component(r, o);
    if (o.version > 1) {
        o.textScale = r.f();
        o.flashTime = r.f();
        o.arrowOffset = r.f();
    }
    if (o.version > 2) {
        r.fs(o.enteredColor);
        r.fs(o.dynamicColor);
    }
}

// UITrigger::Load RB 0x822630B0 (rev 1) [C]: a whole EventTrigger record
// (its own rev 11, RB 0x822123D8) then block_transition. The EventTrigger
// part is skipped field by field here (scene/world_objects.cpp decodes the
// class itself).
void readUITrigger(Rd& r, UITrigger& o) {
    checkVersion(o.version, "UITrigger", 1, 1);
    // RB2 writes EventTrigger rev 12: rev 11's fields, then a u32 (as
    // scene/world_objects.cpp readEventTrigger, card C6) [C data: all 11
    // UITriggers of seldiff, song_select, song_select_details and main read
    // so]; rev 11 alone left every RB2 menu trigger undecoded.
    const uint32_t evRev = version(r, "EventTrigger", 11, 12);
    o.header = r.header();
    auto list = [&] {
        std::vector<std::string> v(r.u32());
        for (auto& s : v) s = r.str();
        return v;
    };
    o.triggerEvents = list();
    const uint32_t anims = r.u32();
    for (uint32_t i = 0; i < anims; ++i) {
        // EventTrigger's Anim: the animatable, blend, wait, delay, enable,
        // rate, start, end, period, type ("range"), scale [C: rev 11].
        UITrigger::Anim a;
        a.name = r.str();
        if (o.anim.empty()) o.anim = a.name;
        a.blend = r.f(), a.wait = r.b(), a.delay = r.f(), a.enable = r.b(), a.rate = r.u32();
        a.start = r.f(), a.end = r.f();
        a.period = r.f();
        a.type = r.str();
        a.scale = r.f();
        o.anims.push_back(a);
    }
    list(), list();  // sounds, shows
    const uint32_t hides = r.u32();
    for (uint32_t i = 0; i < hides; ++i) r.str(), r.f();
    list(), list(), list();  // enable, disable, wait-for events
    r.str();                 // next link
    const uint32_t calls = r.u32();
    for (uint32_t i = 0; i < calls; ++i) r.str(), r.str(), r.str();
    if (evRev >= 12) r.u32();
    if (!o.triggerEvents.empty()) o.event = o.triggerEvents.front();
    o.blockTransition = r.b();
}

void readScreenMask(Rd& r, ScreenMask& o) {
    checkVersion(o.version, "ScreenMask", 0, 2);
    o.header = r.header();
    r.draw(o.draw);
    o.mat = r.str();
    r.fs(o.color);
    if (o.version > 0) r.fs(o.screenRect);
    if (o.version > 1) o.useCamRect = r.b();
}

void readUIColor(Rd& r, UIColor& o) {
    checkVersion(o.version, "UIColor", 0, 0);
    o.header = r.header();
    r.fs(o.color);
}

void readBandPlacer(Rd& r, BandPlacer& o) {
    checkVersion(o.version, "BandPlacer", 2, 2);
    o.header = r.header();
    r.draw(o.draw);
    r.trans(o.trans);
    o.center = r.str();
}

struct UiDecoder {
    std::function<std::unique_ptr<Object>()> make;
    std::function<void(Rd&, Object&)> read;
};

template <class T> UiDecoder dec(void (*fn)(Rd&, T&)) {
    return {[] { return std::unique_ptr<Object>(new T); }, [fn](Rd& r, Object& o) { fn(r, static_cast<T&>(o)); }};
}

const std::map<std::string, UiDecoder>& uiDecoders() {
    static const std::map<std::string, UiDecoder> m = {
        {"UILabel", dec<UILabel>(readUILabel)},
        {"BandLabel", dec<BandLabel>(readBandLabel)},
        {"BandButton", dec<BandButton>(readBandButton)},
        {"UIList", dec<UIList>(readUIList)},
        {"CheckBox", dec<CheckBox>(readPlain<CheckBox>)},
        {"UIPicture", dec<UIPicture>(readPlain<UIPicture>)},
        {"PlayerDiffIcon", dec<PlayerDiffIcon>(readPlayerDiffIcon)},
        {"StarDisplay", dec<StarDisplay>(readStarDisplay)},
        {"InstrumentDifficultyDisplay", dec<InstrumentDifficultyDisplay>(readInstrumentDifficultyDisplay)},
        {"UIProxy", dec<UIProxy>(readUIProxy)},
        {"UIButton", dec<BandButton>(readUIButton)},
        {"BandList", dec<UIList>(readUIList)},
        {"BandSwatch", dec<UIList>(readBandSwatch)},
        {"UISlider", dec<BandSlider>(readUISlider)},
        {"BandHighlight", dec<UIProxy>(readBandHighlight)},
        {"BandSlider", dec<BandSlider>(readBandSlider)},
        {"BandTextEntry", dec<BandTextEntry>(readBandTextEntry)},
        {"UITrigger", dec<UITrigger>(readUITrigger)},
        {"ScreenMask", dec<ScreenMask>(readScreenMask)},
        {"BandPlacer", dec<BandPlacer>(readBandPlacer)},
        {"UIColor", dec<UIColor>(readUIColor)},
    };
    return m;
}

}  // namespace

bool isUiClass(const std::string& cls) { return uiDecoders().count(cls) != 0; }

std::unique_ptr<Object> makeUiObject(const std::string& cls) {
    auto it = uiDecoders().find(cls);
    return it != uiDecoders().end() ? it->second.make() : std::make_unique<Object>();
}

void readUiObject(Object& o, const Bytes& record, size_t& pos) {
    auto it = uiDecoders().find(o.cls);
    if (it == uiDecoders().end()) bad("no UI decoder for " + o.cls);
    Rd r(record, pos);
    it->second.read(r, o);
}

}  // namespace scene
