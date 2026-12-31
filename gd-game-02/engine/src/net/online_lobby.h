// SPDX-License-Identifier: LicenseRef-GDE-PolyForm-NC-1.0.0-plus-terms
// Guitar Dream Engine, https://github.com/mbracali/prj-gd-engine. See LICENSE and LICENSE-ADDITIONAL-TERMS.md.
#pragma once

#include <SDL3/SDL_pixels.h>

#include <string>
#include <vector>

#include "net/online.h"

class Canvas;
class LobbyPreview;
struct SongInfo;
namespace ui {
class PortDraw;
}

// Text with accents on the debug canvas (net/lobby_text.h): the plain letter
// plus a few pixels for the accent. `text` is UTF-8 or Latin-1.
void lobbyText(Canvas& canvas, float x, float y, float scale, SDL_Color color, const std::string& text);
void lobbyTextCentered(Canvas& canvas, float centerX, float y, float scale, SDL_Color color, const std::string& text);

// The online mode's own screens (docs/online.md), drawn on the debug canvas
// like the song list: host or join, the address to type, the lobby where the
// host picks the song and each player his settings, the countdown and the
// result. The lobby holds only what it draws; App (app.cpp) owns the session
// and the song.
// Added by the online face-off mod; not part of the original project.
class OnlineLobby {
public:
    enum class Screen {
        Menu,      // Criar uma partida / Entrar em uma partida / Sair
        EnterIp,   // the guest types the host's address
        Waiting,   // host listening / guest connecting
        Pick,      // connected: the host picks a song; both pick their settings
        Busy,      // loading or counting down
        Result,    // the song's result
        CareerPick,  // the host picks the career band for the career co-op (GH2's own menus follow)
    };
    // CareerPick: the host's bands (their names, with the cash), the slots they are in, and the marked one.
    std::vector<std::string> careerNames;
    std::vector<int> careerSlots;
    int careerCursor = 0;

    // The settings of the Pick screen. The host has all eight, the guest the
    // last six (what is his own: the co-op part, the character, the guitar and
    // its skin, the hyperspeed and the miss sound).
    enum class Row { Mode, Difficulty, Part, Character, Guitar, Skin, Hyper, MissSound };

    // A guitar to pick and its skins (guitars.dta). The first of each list is
    // "", the song's own guitar, which has no skins.
    struct GuitarOpt {
        std::string name;
        std::vector<std::string> skins;
    };

    Screen screen = Screen::Menu;
    int menu = 0;                 // 0 host, 1 join, 2 quit
    bool fromMenu = false;        // opened from the game's main menu: the last row goes back to it
    std::string ip;               // the address being typed (ip or ip:port)
    std::string message;          // the last problem or note, shown in red
    std::string busy;             // Busy: what is happening
    std::vector<std::string> localIps;
    size_t cursor = 0;
    int difficulty = 3;
    int mode = 0;                 // 0 face-off, 1 pro face-off, 2 co-op
    int part = 0;                 // the co-op part this player plays: 0 the guitar (lead), 1 the bass / rhythm (the guest starts on 1)
    bool hyper = false;           // hyperspeed on this machine's screen
    bool missSound = true;        // the miss sound (miss_gtr) of this player's own mistakes, on this machine
    std::vector<std::string> outfits;  // the characters to pick from (outfit names), empty: the song's own
    size_t outfit = 0;            // the picked one
    std::vector<GuitarOpt> guitars;       // the guitars to pick from
    std::vector<GuitarOpt> grimGuitars;   // what the grim plays (the scythe only)
    std::vector<std::string> grimOutfits; // the outfits of the grim
    size_t guitar = 0, skin = 0;          // the picked ones (into guitarChoices() and its skins)
    int focus = 0;                // the setting Left / Right changes (an index into rows())
    // Result.
    std::vector<online::SetlistItem> setlist;  // the songs to play, in order (the host keeps it)
    std::string resultNext;       // Result: what comes next from the setlist, and when
    std::string resultTitle;
    std::vector<std::string> resultLines;

    // Typing into `ip`: only what an address can hold.
    void typeText(const std::string& text);
    void backspace();

    // The settings on show for this role, and which one is focused.
    std::vector<Row> rows(bool host) const;
    Row focusedRow(bool host) const;
    void nextRow(bool host);
    // Left / Right (dir -1 / +1) on the focused setting. True when the
    // look (character, guitar or skin) changed: the other player must be told.
    bool change(bool host, int dir);
    // The picked character's outfit name, "" when there is none to pick from.
    std::string myOutfit() const { return outfit < outfits.size() ? outfits[outfit] : std::string(); }
    // The guitars the picked character can use, and the picked guitar's name and skin.
    const std::vector<GuitarOpt>& guitarChoices() const;
    std::string myGuitar() const;
    std::string mySkin() const;
    online::Look myLook() const { return {myOutfit(), myGuitar(), mySkin(), uint8_t(part == 1 ? 1 : 0)}; }
    // "sg" -> "SG", "flyingv_v2" -> "Flyingv v2"; "" -> "Padrão".
    static std::string plainLabel(const std::string& name);
    // "alterna1" -> "Alterna 1".
    static std::string outfitLabel(const std::string& outfit);

    // The lobby in GH2's look (the menu font and colours, ui/port_draw.h): every screen, the Pick one with the
    // song list, the setlist and the two players' 3D previews (`preview` may be null). Returns true when drawn.
    bool drawGh2(Canvas& canvas, ui::PortDraw& d, const online::Session& net, const std::vector<SongInfo>& songs,
                 LobbyPreview* preview) const;

    // `preview` (may be null) draws the two guitarists beside the settings.
    void draw(Canvas& canvas, const online::Session& net, const std::vector<SongInfo>& songs, bool hasKeyboardHint,
              LobbyPreview* preview = nullptr) const;
};
