// SPDX-License-Identifier: LicenseRef-GDE-PolyForm-NC-1.0.0-plus-terms
// Guitar Dream Engine, https://github.com/mbracali/prj-gd-engine. See LICENSE and LICENSE-ADDITIONAL-TERMS.md.
#include "net/online_lobby.h"

#include <SDL3/SDL.h>

#include <algorithm>
#include <cctype>
#include <cstdio>

#include "game/rules.h"
#include "game/song_db.h"
#include "net/lobby_preview.h"
#include "net/lobby_text.h"
#include "render/canvas.h"
#include "ui/port_draw.h"

namespace {

const SDL_Color kText{235, 235, 240, 255}, kDim{150, 150, 165, 255}, kAccent{255, 210, 80, 255}, kBad{240, 90, 80, 255},
    kGood{110, 220, 130, 255}, kPanel{40, 34, 60, 255}, kSel{50, 44, 70, 255};

const char* difficultyLabel(int d) {
    static const char* names[] = {"Fácil", "Médio", "Difícil", "Expert"};
    return names[std::clamp(d, 0, 3)];
}

const char* modeLabel(int m) { return m == 2 ? "Co-op" : m == 1 ? "Pro Face-off" : "Face-off"; }
const char* modeNote(int m) {
    return m == 2   ? "juntos: guitarra (anfitrião) e baixo ou ritmo; a banda divide pontos e Star Power"
           : m == 1 ? "os dois tocam todas as notas da música"
                    : "cada um toca os seus trechos, em turnos";
}

void menuRow(Canvas& c, float y, const char* label, bool selected) {
    if (selected) c.fillRect(380, y - 6, 520, 44, kSel);
    lobbyTextCentered(c, kScreenW * 0.5f, y, 3, selected ? kAccent : kText, label);
}

// One setting of the Pick screen: the label and the value (between arrows
// when it has the focus).
void settingRow(Canvas& c, float y, bool focused, const std::string& label, const std::string& value) {
    if (focused) c.fillRect(36, y - 4, 644, 26, kSel);
    const SDL_Color col = focused ? kAccent : kText;
    lobbyText(c, 50, y, 2, col, label);
    lobbyText(c, 290, y, 2, col, focused ? "< " + value + " >" : value);
}

// `text` cut to `max` characters, with ".." when it was longer (UTF-8 or Latin-1: by glyphs).
std::string fit(const std::string& text, size_t max) {
    const lobbytext::Layout l = lobbytext::layout(text);
    if (size_t(l.glyphs) <= max) return text;
    // Cut on a character boundary: a UTF-8 continuation byte never starts the cut.
    size_t n = 0, glyphs = 0;
    while (n < text.size() && glyphs + 2 < max) {
        ++n;
        while (n < text.size() && (static_cast<unsigned char>(text[n]) & 0xC0) == 0x80) ++n;
        ++glyphs;
    }
    return text.substr(0, n) + "..";
}

// `text` broken into lines of at most `max` glyphs, at spaces (a word longer than
// a line is cut by fit()).
std::vector<std::string> wrapLines(const std::string& text, size_t max) {
    std::vector<std::string> lines;
    std::string line;
    size_t pos = 0;
    while (pos < text.size()) {
        size_t end = text.find(' ', pos);
        if (end == std::string::npos) end = text.size();
        const std::string word = fit(text.substr(pos, end - pos), max);
        const std::string joined = line.empty() ? word : line + " " + word;
        if (!line.empty() && size_t(lobbytext::layout(joined).glyphs) > max) {
            lines.push_back(line);
            line = word;
        } else {
            line = joined;
        }
        pos = end + 1;
    }
    if (!line.empty()) lines.push_back(line);
    return lines;
}

}  // namespace

void lobbyText(Canvas& c, float x, float y, float scale, SDL_Color color, const std::string& text) {
    const lobbytext::Layout l = lobbytext::layout(text);
    c.text(x, y, scale, color, l.ascii);
    for (const lobbytext::Pixel& p : l.marks) c.fillRect(x + float(p.x) * scale, y + float(p.y) * scale, scale, scale, color);
}

void lobbyTextCentered(Canvas& c, float cx, float y, float scale, SDL_Color color, const std::string& text) {
    const lobbytext::Layout l = lobbytext::layout(text);
    lobbyText(c, cx - float(l.glyphs) * 8.0f * scale * 0.5f, y, scale, color, text);
}

void OnlineLobby::typeText(const std::string& text) {
    for (char ch : text) {
        const bool ok = (ch >= '0' && ch <= '9') || ch == '.' || ch == ':' || ch == '-' || (ch >= 'a' && ch <= 'z') || (ch >= 'A' && ch <= 'Z');
        if (ok && ip.size() < 60) ip.push_back(ch);
    }
}

void OnlineLobby::backspace() {
    if (!ip.empty()) ip.pop_back();
}

std::vector<OnlineLobby::Row> OnlineLobby::rows(bool host) const {
    if (host) return {Row::Mode, Row::Difficulty, Row::Part, Row::Character, Row::Guitar, Row::Skin, Row::Hyper, Row::MissSound};
    return {Row::Part, Row::Character, Row::Guitar, Row::Skin, Row::Hyper, Row::MissSound};
}

OnlineLobby::Row OnlineLobby::focusedRow(bool host) const {
    const std::vector<Row> r = rows(host);
    return r[size_t(std::clamp(focus, 0, int(r.size()) - 1))];
}

void OnlineLobby::nextRow(bool host) { focus = (std::clamp(focus, 0, int(rows(host).size()) - 1) + 1) % int(rows(host).size()); }

const std::vector<OnlineLobby::GuitarOpt>& OnlineLobby::guitarChoices() const {
    static const std::vector<GuitarOpt> kNone(1);
    const std::string o = myOutfit();
    const bool grim = std::find(grimOutfits.begin(), grimOutfits.end(), o) != grimOutfits.end();
    const std::vector<GuitarOpt>& list = grim && !grimGuitars.empty() ? grimGuitars : guitars;
    return list.empty() ? kNone : list;
}

std::string OnlineLobby::myGuitar() const {
    const auto& g = guitarChoices();
    return guitar < g.size() ? g[guitar].name : std::string();
}

std::string OnlineLobby::mySkin() const {
    const auto& g = guitarChoices();
    if (guitar >= g.size() || g[guitar].skins.empty()) return {};
    return g[guitar].skins[std::min(skin, g[guitar].skins.size() - 1)];
}

bool OnlineLobby::change(bool host, int dir) {
    auto step = [dir](size_t& i, size_t n) { i = (i + (dir < 0 ? n - 1 : 1)) % n; };
    switch (focusedRow(host)) {
    case Row::Mode: mode = (mode + (dir < 0 ? 2 : 1)) % 3; break;
    case Row::Difficulty: difficulty = std::clamp(difficulty + dir, 0, 3); break;
    case Row::Part: part = 1 - std::clamp(part, 0, 1); return true;  // the other player is told (the look carries it)
    case Row::Hyper: hyper = !hyper; break;
    case Row::MissSound: missSound = !missSound; break;
    case Row::Character: {
        if (outfits.size() < 2) return false;
        const std::string was = myGuitar(), skinWas = mySkin();
        step(outfit, outfits.size());
        // The same guitar (and skin) when the new character can use it, else the song's own.
        const auto& g = guitarChoices();
        guitar = 0, skin = 0;
        for (size_t i = 0; i < g.size(); ++i)
            if (g[i].name == was) {
                guitar = i;
                for (size_t k = 0; k < g[i].skins.size(); ++k)
                    if (g[i].skins[k] == skinWas) skin = k;
            }
        return true;
    }
    case Row::Guitar: {
        const size_t n = guitarChoices().size();
        if (n < 2) return false;
        step(guitar, n);
        skin = 0;
        return true;
    }
    case Row::Skin: {
        const auto& g = guitarChoices();
        if (guitar >= g.size() || g[guitar].skins.size() < 2) return false;
        step(skin, g[guitar].skins.size());
        return true;
    }
    }
    return false;
}

std::string OnlineLobby::plainLabel(const std::string& name) {
    if (name.empty()) return "Padrão";
    std::string out = name;
    for (char& ch : out)
        if (ch == '_') ch = ' ';
    if (out.size() <= 3) {
        for (char& ch : out) ch = char(std::toupper(static_cast<unsigned char>(ch)));
    } else {
        out[0] = char(std::toupper(static_cast<unsigned char>(out[0])));
    }
    return out;
}

std::string OnlineLobby::outfitLabel(const std::string& name) {
    if (name.empty()) return "Padrão da música";
    std::string base = name, digits;
    while (!base.empty() && std::isdigit(static_cast<unsigned char>(base.back()))) digits.insert(digits.begin(), base.back()), base.pop_back();
    for (char& ch : base)
        if (ch == '_') ch = ' ';
    if (!base.empty()) base[0] = char(std::toupper(static_cast<unsigned char>(base[0])));
    return digits.empty() ? base : base + " " + digits;
}

namespace {

using ui::PortDraw;
using Col = PortDraw::Color;
constexpr Col kBadCol{1, 0.36f, 0.3f, 1};

// GH2's menu font is indexed by byte (Latin-1); the lobby's texts are UTF-8 (or the game's own Latin-1 song names).
// Valid two-byte UTF-8 sequences up to U+00FF become one byte; anything else is left as it is.
std::string toLatin1(const std::string& s) {
    std::string out;
    out.reserve(s.size());
    for (size_t i = 0; i < s.size(); ++i) {
        const unsigned char c = static_cast<unsigned char>(s[i]);
        if ((c == 0xC2 || c == 0xC3) && i + 1 < s.size() && (static_cast<unsigned char>(s[i + 1]) & 0xC0) == 0x80) {
            out.push_back(char(((c & 0x03) << 6) | (static_cast<unsigned char>(s[i + 1]) & 0x3F)));
            ++i;
        } else if (c >= 0xC4 && c < 0xF8 && i + 1 < s.size() && (static_cast<unsigned char>(s[i + 1]) & 0xC0) == 0x80) {
            // a letter beyond Latin-1 (a real UTF-8 sequence): a '?' for the whole sequence. A lone byte of
            // 0xC4..0xF7 is already Latin-1 (the game's song names) and stays as it is.
            out.push_back('?');
            while (i + 1 < s.size() && (static_cast<unsigned char>(s[i + 1]) & 0xC0) == 0x80) ++i;
        } else {
            out.push_back(char(c));
        }
    }
    return out;
}

// Text in the menu font: `align` is the text's anchor (0x22 centred on both axes, 0x21 left, 0x24 right).
void put(PortDraw& d, const std::string& s, float x, float y, float h, const Col& c, uint32_t align = 0x22) {
    d.text(toLatin1(s), x, y, h, c, align);
}

// GH2's dark panel: the box, its thin edge and the red-orange bar along its top.
void panel(PortDraw& d, float x0, float y0, float x1, float y1) {
    d.quad(x0, y0, x1, y1, PortDraw::kBox);
    d.frame(x0, y0, x1, y1, 1.5f, PortDraw::kEdge);
    d.quad(x0, y0, x1, y0 + 5, PortDraw::kAccent);
}

// The screen's background and heading.
void backdrop(PortDraw& d, const char* title, const char* sub) {
    d.quad(0, 0, kScreenW, kScreenH, {0.035f, 0.025f, 0.04f, 1});
    d.quad(0, 0, kScreenW, 150, {0.1f, 0.03f, 0.02f, 0.55f});
    d.quad(0, 150, kScreenW, 153, PortDraw::kAccent);
    put(d, title, kScreenW * 0.5f, 62, 56, PortDraw::kTitle);
    put(d, sub, kScreenW * 0.5f, 118, 22, PortDraw::kDim);
}

// A menu row with the gold bar of focus and a marker at its left.
void menuItem(PortDraw& d, float x0, float x1, float cy, const std::string& label, bool focused) {
    if (focused) {
        d.quad(x0, cy - 30, x1, cy + 30, PortDraw::kFocusBar);
        d.triangle(x0 + 18, cy - 11, x0 + 18, cy + 11, x0 + 36, cy, PortDraw::kGold);
    }
    put(d, label, (x0 + x1) * 0.5f, cy, 34, focused ? PortDraw::kFocused : PortDraw::kNormal);
}

// `lines` centred one under the other from `y`, wrapped to `width`.
float paragraph(PortDraw& d, const std::string& s, float cx, float y, float h, float width, const Col& c) {
    // Wrapped as Latin-1 (what the font measures) and drawn as it is: put() would convert a second time.
    for (const std::string& l : d.wrap(toLatin1(s), width, h)) d.text(l, cx, y, h, c, 0x22), y += h * 1.35f;
    return y;
}

// `s` in the menu font, cut with "..." to fit `w` pixels (a song name may be long).
void putFit(PortDraw& d, const std::string& s, float x, float y, float h, float w, const Col& c, uint32_t align = 0x21) {
    d.text(d.fit(toLatin1(s), h, w, PortDraw::kFont), x, y, h, c, align);
}

// A line of the Pick screen's list: the gold bar of focus and a marker at its left.
void listBar(PortDraw& d, float x0, float x1, float cy, float half) {
    d.quad(x0, cy - half, x1, cy + half, PortDraw::kFocusBar);
    d.triangle(x0 + 8, cy - 7, x0 + 8, cy + 7, x0 + 21, cy, PortDraw::kGold);
}

// One setting of the Pick screen: the label, and the value between gold arrows when it has the focus.
void settingItem(PortDraw& d, float x0, float x1, float cy, bool focused, const std::string& label, const std::string& value) {
    constexpr float kH = 22, kValueX = 250;
    if (focused) listBar(d, x0, x1, cy, 14);
    const Col& col = focused ? PortDraw::kFocused : PortDraw::kNormal;
    put(d, label, x0 + 28, cy, kH, col, 0x21);
    const std::string v = toLatin1(value);
    d.text(v, x0 + kValueX, cy, kH, col, 0x21);  // already Latin-1: put() would convert a second time
    if (focused) {
        const float vx = x0 + kValueX, w = d.width(v, kH);
        d.triangle(vx - 8, cy - 7, vx - 8, cy + 7, vx - 20, cy, PortDraw::kGold);
        d.triangle(vx + w + 8, cy - 7, vx + w + 8, cy + 7, vx + w + 20, cy, PortDraw::kGold);
    }
}

}  // namespace

bool OnlineLobby::drawGh2(Canvas& c, PortDraw& d, const online::Session& net, const std::vector<SongInfo>& songs,
                          LobbyPreview* preview) const {
    const bool host = net.role() == online::Role::Host;
    constexpr float kCx = kScreenW * 0.5f;
    c.begin({0, 0, 0, 255});
    bool previewDrawn[4] = {false, false, false, false};  // the Pick screen's previews, set in pass 0
    for (int pass : {0, 1}) {
        d.begin(pass);
        backdrop(d, "DUELO ONLINE", "Guitar Hero II  -  vence a maior pontuação");
        switch (screen) {
        case Screen::Menu: {
            panel(d, 340, 190, 940, 420);
            const char* labels[3] = {"Criar uma partida", "Entrar em uma partida", fromMenu ? "Voltar ao menu" : "Sair"};
            for (int i = 0; i < 3; ++i) menuItem(d, 350, 930, 250 + float(i) * 70, labels[i], menu == i);
            panel(d, 190, 460, 1090, 630);
            put(d, "Jogando pelo RadminVPN (ou outra VPN / rede local)?", kCx, 500, 26, PortDraw::kGold);
            float y = paragraph(d, "Um de vocês escolhe Criar e passa o endereço IP mostrado para o outro.", kCx, 543, 20, 840, PortDraw::kNormal);
            paragraph(d, "O outro escolhe Entrar e digita esse endereço. Os dois precisam do mesmo disco do jogo.", kCx, y, 20, 840, PortDraw::kNormal);
            put(d, "Cima / Baixo: escolher     Enter: confirmar     Esc: voltar", kCx, 604, 18, PortDraw::kDim);
            break;
        }
        case Screen::EnterIp: {
            panel(d, 240, 190, 1040, 450);
            put(d, "Digite o endereço IP do anfitrião", kCx, 245, 32, PortDraw::kGold);
            d.quad(340, 290, 940, 360, {0, 0, 0, 0.7f});
            d.frame(340, 290, 940, 360, 2, PortDraw::kGold);
            const std::string shown = toLatin1(ip);
            put(d, shown, 362, 325, 36, PortDraw::kFocused, 0x21);
            if ((SDL_GetTicks() / 500) % 2 == 0) d.quad(362 + d.width(shown, 36) + 4, 303, 362 + d.width(shown, 36) + 8, 347, PortDraw::kFocused);
            paragraph(d, "Por exemplo 26.12.34.56  (acrescente :porta se o anfitrião mudou a porta)", kCx, 395, 20, 700, PortDraw::kDim);
            put(d, "Enter: conectar     Esc: voltar     Ctrl+V: colar", kCx, 430, 18, PortDraw::kDim);
            break;
        }
        case Screen::Waiting:
            panel(d, 240, 190, 1040, 560);
            if (host) {
                put(d, "Aguardando o outro jogador...", kCx, 245, 34, PortDraw::kGold);
                put(d, "Peça ao seu amigo para Entrar com um destes endereços:", kCx, 295, 22, PortDraw::kNormal);
                float y = 350;
                if (localIps.empty()) put(d, "Nenhum endereço de rede encontrado: a VPN está ligada?", kCx, y, 24, kBadCol), y += 50;
                for (const std::string& a : localIps) {
                    const bool radmin = a.rfind("26.", 0) == 0;
                    put(d, a + (radmin ? "   (RadminVPN)" : ""), kCx, y, 36, radmin ? PortDraw::kOn : PortDraw::kFocused);
                    y += 52;
                }
                paragraph(d, "Porta " + std::to_string(online::kDefaultPort) + " (TCP). Pela internet, sem VPN, o anfitrião precisa abrir essa porta no roteador.",
                          kCx, 520, 18, 720, PortDraw::kDim);
            } else {
                put(d, net.status(), kCx, 330, 34, PortDraw::kGold);
                put(d, ip, kCx, 385, 24, PortDraw::kDim);
            }
            put(d, "Esc: cancelar", kCx, 604, 18, PortDraw::kDim);
            break;
        case Screen::Busy:
            panel(d, 240, 250, 1040, 470);
            put(d, busy, kCx, 340, 38, PortDraw::kGold);
            if (net.clockReady()) {
                char buf[96];
                std::snprintf(buf, sizeof buf, "ping %.0f ms, o adversário aparece %.0f ms atrás", net.rttMs(), double(net.delayMs()));
                put(d, buf, kCx, 410, 20, PortDraw::kDim);
            }
            break;
        case Screen::Result: {
            panel(d, 240, 190, 1040, 540);
            put(d, resultTitle, kCx, 250, 52, PortDraw::kTitle);
            // 30 high, smaller for a line wider than the panel (such as "Adversário (anfitrião): 246996  (989 notas,
            // maior sequência 175)"): nothing is cut, the streak stays readable.
            for (size_t i = 0; i < resultLines.size(); ++i) {
                const std::string l = toLatin1(resultLines[i]);
                float h = 30;
                if (const float w = d.width(l, h); w > 760) h = std::max(18.0f, h * 760 / w);
                d.text(l, kCx, 325 + float(i) * 52, h, PortDraw::kFocused, 0x22);
            }
            if (!resultNext.empty()) put(d, resultNext, kCx, 500, 26, PortDraw::kOn);
            put(d, host ? (setlist.empty() ? "Enter: escolher outra música     Esc: sair" : "Enter: começar já a próxima     Esc: sair")
                        : "Enter: voltar ao lobby     Esc: sair",
                kCx, 604, 18, PortDraw::kDim);
            break;
        }
        case Screen::Pick: {
            // The connection line; a message (an error) takes its place, the lists below leave no room for it.
            if (!message.empty()) put(d, message, kCx, 176, 20, kBadCol);
            else put(d, net.status(), kCx, 176, 20, PortDraw::kOn);

            // The settings (the host has eight, the guest six) and the note of the focused one.
            const std::vector<Row> shown = rows(host);
            const Row focused = focusedRow(host);
            panel(d, 30, 190, 630, 448);
            float y = 212;
            std::string note;
            for (Row r : shown) {
                const bool f = r == focused;
                switch (r) {
                case Row::Mode:
                    settingItem(d, 36, 624, y, f, "Modo", modeLabel(mode));
                    if (f) note = modeNote(mode);
                    break;
                case Row::Difficulty: settingItem(d, 36, 624, y, f, "Dificuldade", difficultyLabel(difficulty)); break;
                case Row::Part:
                    settingItem(d, 36, 624, y, f, "Parte (co-op)", part == 1 ? "Baixo / Ritmo" : "Guitarra");
                    if (f) note = "só vale no Co-op: a sua parte, escolhida sem depender da do outro jogador";
                    break;
                case Row::Character:
                    settingItem(d, 36, 624, y, f, "Personagem", outfits.empty() ? "Padrão da música" : outfitLabel(myOutfit()));
                    if (f) note = "quem aparece no palco, para os dois";
                    break;
                case Row::Guitar:
                    settingItem(d, 36, 624, y, f, "Guitarra", plainLabel(myGuitar()));
                    if (f) note = "só muda a aparência, não a jogada";
                    break;
                case Row::Skin: {
                    const std::string s = mySkin();
                    settingItem(d, 36, 624, y, f, "Skin", s.empty() ? "-" : plainLabel(s));
                    if (f) note = "a pintura da guitarra escolhida";
                    break;
                }
                case Row::Hyper:
                    settingItem(d, 36, 624, y, f, "Hyperspeed", hyper ? "Ligado" : "Desligado");
                    if (f) note = "só muda a velocidade na sua tela";
                    break;
                case Row::MissSound:
                    settingItem(d, 36, 624, y, f, "Som de erro", missSound ? "Ligado" : "Desligado");
                    if (f) note = "o som dos SEUS erros; plateia e Star Power seguem";
                    break;
                }
                y += 30;
            }
            {
                float ny = 466;
                for (const std::string& l : d.wrap(toLatin1(note), 590, 17)) d.text(l, 36, ny, 17, PortDraw::kDim, 0x21), ny += 21;
            }

            // The two guitarists, and below each its guitar alone: mine and the other player's.
            struct Side {
                const char* title;
                online::Look look;
                float x;
            };
            const Side sides[2] = {{"Você", myLook(), 660.0f}, {"Adversário", net.remoteLook(), 970.0f}};
            constexpr float kPw = 290;
            for (int s = 0; s < 2; ++s) {
                const Side& p = sides[s];
                d.quad(p.x, 190, p.x + kPw, 384, PortDraw::kBox);
                d.quad(p.x, 390, p.x + kPw, 470, PortDraw::kBox);
                // The 3D previews draw in the first pass (they flush the canvas); the text of a missing one in the second.
                if (pass == 0) {
                    previewDrawn[s * 2] = preview && preview->draw(c, p.look, p.x, 190, kPw, 194);
                    previewDrawn[s * 2 + 1] = preview && preview->drawGuitar(c, p.look, p.x, 390, kPw, 80);
                } else {
                    if (!previewDrawn[s * 2]) put(d, p.look.outfit.empty() ? "aparece o da música" : "sem prévia", p.x + kPw * 0.5f, 287, 18, PortDraw::kDim);
                    if (!previewDrawn[s * 2 + 1])
                        put(d, p.look.guitar.empty() ? "guitarra da música" : "sem prévia", p.x + kPw * 0.5f, 430, 18, PortDraw::kDim);
                }
                d.frame(p.x, 190, p.x + kPw, 384, 1.5f, PortDraw::kEdge);
                d.frame(p.x, 390, p.x + kPw, 470, 1.5f, PortDraw::kEdge);
                putFit(d, std::string(p.title) + ": " + (p.look.outfit.empty() ? "Padrão da música" : outfitLabel(p.look.outfit)), p.x + 8, 204, 17,
                       kPw - 16, PortDraw::kGold);
                std::string g = p.look.guitar.empty() ? "Padrão" : plainLabel(p.look.guitar);
                if (!p.look.skin.empty()) g += " - " + plainLabel(p.look.skin);
                putFit(d, g, p.x + 8, 482, 16, kPw - 16, PortDraw::kNormal);
            }

            // The songs (both players browse them) and the setlist beside them.
            panel(d, 30, 494, 630, 690);
            const int rowsShown = 7;
            const size_t first = cursor >= size_t(rowsShown / 2)
                                     ? std::min(cursor - size_t(rowsShown / 2), songs.size() > size_t(rowsShown) ? songs.size() - size_t(rowsShown) : 0)
                                     : 0;
            for (size_t i = first; i < songs.size() && i < first + size_t(rowsShown); ++i) {
                const bool sel = i == cursor;
                const float ly = 518 + float(i - first) * 25;
                if (sel) listBar(d, 36, 624, ly, 12);
                putFit(d, songs[i].name + "  -  " + songs[i].artist, 62, ly, 17, 556, sel ? PortDraw::kFocused : PortDraw::kNormal);
            }
            panel(d, 660, 494, 1260, 690);
            put(d, "Setlist (" + std::to_string(setlist.size()) + "/" + std::to_string(online::kMaxSetlist) + ")", 676, 513, 18, PortDraw::kGold, 0x21);
            if (setlist.empty()) put(d, "vazia: A adiciona a música marcada", 676, 545, 17, PortDraw::kDim, 0x21);
            const uint8_t me = host ? 0 : 1;
            for (size_t i = 0; i < setlist.size(); ++i) {
                std::string name = setlist[i].song;
                for (const SongInfo& s : songs)
                    if (s.id == setlist[i].song) name = s.name;
                putFit(d, std::to_string(i + 1) + ". " + name + (setlist[i].owner == me ? "  (você)" : "  (adv.)"), 676, 536 + float(i) * 15.5f, 14, 570,
                       i == 0 ? PortDraw::kOn : PortDraw::kNormal);
            }
            put(d,
                host ? "Cima/Baixo: música   A: pôr na setlist   D: tirar   Tab: próxima opção   Enter: jogar   C: carreira co-op   Esc: sair"
                     : "Cima / Baixo: música   A: pôr na setlist   D: tirar a sua última   Tab: próxima opção   Esq. / Dir.: mudar   Esc: sair",
                kCx, 704, 16, PortDraw::kDim);
            break;
        }
        case Screen::CareerPick: {
            panel(d, 340, 170, 940, 560);
            put(d, "CARREIRA EM CO-OP", kCx, 205, 32, PortDraw::kGold);
            paragraph(d, "Escolha a banda da carreira do anfitrião. O progresso conta e é salvo só no anfitrião.", kCx, 240, 18, 560, PortDraw::kDim);
            for (size_t i = 0; i < careerNames.size() && i < 4; ++i) menuItem(d, 350, 930, 320 + float(i) * 60, toLatin1(careerNames[i]), int(i) == careerCursor);
            if (careerNames.empty()) put(d, "Nenhuma banda na carreira. Crie uma no modo Carreira.", kCx, 340, 22, kBadCol);
            put(d, "Cima / Baixo: escolher     Enter: começar     Esc: voltar", kCx, 530, 18, PortDraw::kDim);
            break;
        }
        }
        if (!message.empty() && screen != Screen::Pick) put(d, message, kCx, 660, 24, kBadCol);
    }
    c.end();
    return true;
}

void OnlineLobby::draw(Canvas& c, const online::Session& net, const std::vector<SongInfo>& songs, bool keyboard,
                       LobbyPreview* preview) const {
    c.begin({14, 12, 20, 255});
    lobbyTextCentered(c, kScreenW * 0.5f, 50, 4, kText, "DUELO ONLINE");
    lobbyTextCentered(c, kScreenW * 0.5f, 95, 1.5f, kDim, "Guitar Hero II  -  vence a maior pontuação");

    const bool host = net.role() == online::Role::Host;
    switch (screen) {
    case Screen::Menu:
        menuRow(c, 230, "Criar uma partida", menu == 0);
        menuRow(c, 290, "Entrar em uma partida", menu == 1);
        menuRow(c, 350, fromMenu ? "Voltar ao menu" : "Sair", menu == 2);
        c.fillRect(190, 470, 900, 150, kPanel);
        lobbyTextCentered(c, kScreenW * 0.5f, 490, 1.8f, kText, "Jogando pelo RadminVPN (ou outra VPN / rede local)?");
        lobbyTextCentered(c, kScreenW * 0.5f, 520, 1.5f, kDim, "Um de vocês escolhe Criar e passa o endereço IP mostrado para o outro.");
        lobbyTextCentered(c, kScreenW * 0.5f, 545, 1.5f, kDim, "O outro escolhe Entrar e digita esse endereço. Os dois precisam do mesmo disco do jogo.");
        lobbyTextCentered(c, kScreenW * 0.5f, 580, 1.5f, kDim, "Cima / Baixo: escolher    Enter: confirmar    Esc: voltar");
        break;
    case Screen::EnterIp: {
        lobbyTextCentered(c, kScreenW * 0.5f, 200, 2.5f, kAccent, "Digite o endereço IP do anfitrião");
        c.fillRect(340, 260, 600, 60, kPanel);
        const bool blink = (SDL_GetTicks() / 500) % 2 == 0;
        lobbyTextCentered(c, kScreenW * 0.5f, 278, 3, kText, ip + (blink ? "_" : " "));
        lobbyTextCentered(c, kScreenW * 0.5f, 350, 1.5f, kDim, "Por exemplo 26.12.34.56  (acrescente :porta se o anfitrião mudou a porta)");
        lobbyTextCentered(c, kScreenW * 0.5f, 385, 1.5f, kDim, keyboard ? "Enter: conectar    Esc: voltar    Ctrl+V: colar" : "Enter: conectar    Esc: voltar");
        break;
    }
    case Screen::Waiting:
        if (host) {
            lobbyTextCentered(c, kScreenW * 0.5f, 190, 2.5f, kAccent, "Aguardando o outro jogador...");
            lobbyTextCentered(c, kScreenW * 0.5f, 240, 1.8f, kText, "Peça ao seu amigo para Entrar com um destes endereços:");
            float y = 290;
            if (localIps.empty()) lobbyTextCentered(c, kScreenW * 0.5f, y, 2, kBad, "Nenhum endereço de rede encontrado: a VPN está ligada?");
            for (const std::string& a : localIps) {
                const bool radmin = a.rfind("26.", 0) == 0;
                lobbyTextCentered(c, kScreenW * 0.5f, y, 3, radmin ? kGood : kText, a + (radmin ? "   (RadminVPN)" : ""));
                y += 48;
            }
            lobbyTextCentered(c, kScreenW * 0.5f, y + 20, 1.5f, kDim,
                              "Porta " + std::to_string(online::kDefaultPort) + " (TCP). Pela internet, sem VPN, o anfitrião precisa abrir essa porta no roteador.");
        } else {
            lobbyTextCentered(c, kScreenW * 0.5f, 260, 2.5f, kAccent, net.status());
            lobbyTextCentered(c, kScreenW * 0.5f, 310, 1.8f, kDim, ip);
        }
        lobbyTextCentered(c, kScreenW * 0.5f, 600, 1.5f, kDim, "Esc: cancelar");
        break;
    case Screen::Pick: {
        lobbyTextCentered(c, kScreenW * 0.5f, 120, 1.8f, kGood, net.status());
        const std::vector<Row> shown = rows(host);
        const Row focused = focusedRow(host);
        float y = 150.0f;
        std::string note;
        for (Row r : shown) {
            const bool f = r == focused;
            switch (r) {
            case Row::Mode:
                settingRow(c, y, f, "Modo", modeLabel(mode));
                if (f) note = modeNote(mode);
                break;
            case Row::Difficulty: settingRow(c, y, f, "Dificuldade", difficultyLabel(difficulty)); break;
            case Row::Part:
                settingRow(c, y, f, "Parte (co-op)", part == 1 ? "Baixo / Ritmo" : "Guitarra");
                if (f) note = "só vale no Co-op: a sua parte, escolhida sem depender da do outro jogador";
                break;
            case Row::Character:
                settingRow(c, y, f, "Personagem", outfits.empty() ? "Padrão da música" : outfitLabel(myOutfit()));
                if (f) note = "quem aparece no palco, para os dois";
                break;
            case Row::Guitar:
                settingRow(c, y, f, "Guitarra", plainLabel(myGuitar()));
                if (f) note = "só muda a aparência, não a jogada";
                break;
            case Row::Skin: {
                const std::string s = mySkin();
                settingRow(c, y, f, "Skin", s.empty() ? "-" : plainLabel(s));
                if (f) note = "a pintura da guitarra escolhida";
                break;
            }
            case Row::Hyper:
                settingRow(c, y, f, "Hyperspeed", hyper ? "Ligado" : "Desligado");
                if (f) note = "só muda a velocidade na sua tela";
                break;
            case Row::MissSound:
                settingRow(c, y, f, "Som de erro", missSound ? "Ligado" : "Desligado");
                if (f) note = "o som dos SEUS erros; plateia e Star Power seguem";
                break;
            }
            y += 28;
        }
        // The note under the settings stops short of the previews (from x = 690): 52 glyphs of 12 pixels from x = 50.
        {
            float ny = y + 2;
            for (const std::string& part : wrapLines(note, 52)) lobbyText(c, 50, ny, 1.5f, kDim, part), ny += 18;
        }

        // The two guitarists, and below each its guitar alone: mine and the
        // other player's.
        struct Panel {
            const char* title;
            online::Look look;
            float x;
        };
        const Panel panels[2] = {{"Você", myLook(), 690.0f}, {"Adversário", net.remoteLook(), 980.0f}};
        for (const Panel& p : panels) {
            c.fillRect(p.x, 146, 270, 200, kPanel);
            c.fillRect(p.x, 350, 270, 100, kPanel);
            const bool drawn = preview && preview->draw(c, p.look, p.x, 146, 270, 200);
            if (!drawn) lobbyTextCentered(c, p.x + 135, 236, 1.5f, kDim, p.look.outfit.empty() ? "aparece o da música" : "sem prévia");
            const bool drawnGuitar = preview && preview->drawGuitar(c, p.look, p.x, 350, 270, 100);
            if (!drawnGuitar) lobbyTextCentered(c, p.x + 135, 394, 1.5f, kDim, p.look.guitar.empty() ? "guitarra da música" : "sem prévia");
            lobbyText(c, p.x + 6, 150, 1.5f, kAccent, std::string(p.title) + ": " + (p.look.outfit.empty() ? "Padrão da música" : outfitLabel(p.look.outfit)));
            std::string g = p.look.guitar.empty() ? "Padrão" : plainLabel(p.look.guitar);
            if (!p.look.skin.empty()) g += " - " + plainLabel(p.look.skin);
            lobbyText(c, p.x + 6, 352, 1.5f, kText, g);
        }
        // The songs (both players browse them) and the setlist beside them.
        const int rowsShown = 8;
        const size_t first = cursor >= size_t(rowsShown / 2) ? std::min(cursor - size_t(rowsShown / 2), songs.size() > size_t(rowsShown) ? songs.size() - size_t(rowsShown) : 0) : 0;
        for (size_t i = first; i < songs.size() && i < first + size_t(rowsShown); ++i) {
            const bool sel = i == cursor;
            const float ly = 472 + float(i - first) * 26;
            if (sel) c.fillRect(36, ly - 3, 650, 25, kSel);
            lobbyText(c, 44, ly, 1.8f, sel ? SDL_Color{255, 255, 255, 255} : SDL_Color{180, 180, 190, 255},
                      fit(songs[i].name + "  -  " + songs[i].artist, 44));
        }
        lobbyText(c, 700, 462, 1.5f, kAccent, "Setlist (" + std::to_string(setlist.size()) + "/" + std::to_string(online::kMaxSetlist) + ")");
        if (setlist.empty()) lobbyText(c, 700, 486, 1.5f, kDim, "vazia: A adiciona a música marcada");
        const uint8_t me = host ? 0 : 1;
        for (size_t i = 0; i < setlist.size(); ++i) {
            std::string name = setlist[i].song;
            for (const SongInfo& s : songs)
                if (s.id == setlist[i].song) name = s.name;
            const float ly = 482 + float(i) * 21;
            lobbyText(c, 700, ly, 1.5f, i == 0 ? kGood : kText,
                      std::to_string(i + 1) + ". " + fit(name, 30) + (setlist[i].owner == me ? "  (você)" : "  (adv.)"));
        }
        if (host)
            lobbyText(c, 40, 702, 1.3f, kDim,
                      "Cima / Baixo: música   A: pôr na setlist   D: tirar a sua última   Tab: próxima opção   Enter: jogar   Esc: sair");
        else
            lobbyText(c, 40, 702, 1.3f, kDim,
                      "Cima / Baixo: música   A: pôr na setlist   D: tirar a sua última   Tab: próxima opção   Esq. / Dir.: mudar   Esc: sair");
        break;
    }
    case Screen::Busy:
        lobbyTextCentered(c, kScreenW * 0.5f, 300, 3, kAccent, busy);
        if (net.clockReady()) {
            char buf[96];
            std::snprintf(buf, sizeof buf, "ping %.0f ms, o adversário aparece %.0f ms atrás", net.rttMs(), double(net.delayMs()));
            lobbyTextCentered(c, kScreenW * 0.5f, 360, 1.5f, kDim, buf);
        }
        break;
    case Screen::Result:
        lobbyTextCentered(c, kScreenW * 0.5f, 170, 4, kAccent, resultTitle);
        for (size_t i = 0; i < resultLines.size(); ++i) lobbyTextCentered(c, kScreenW * 0.5f, 260 + float(i) * 44, 2.5f, kText, resultLines[i]);
        if (!resultNext.empty()) lobbyTextCentered(c, kScreenW * 0.5f, 520, 2, kGood, resultNext);
        lobbyTextCentered(c, kScreenW * 0.5f, 600, 1.5f, kDim,
                          host ? (setlist.empty() ? "Enter: escolher outra música    Esc: sair" : "Enter: começar já a próxima    Esc: sair")
                               : "Enter: voltar ao lobby    Esc: sair");
        break;
    case Screen::CareerPick:
        lobbyTextCentered(c, kScreenW * 0.5f, 170, 3, kAccent, "CARREIRA EM CO-OP");
        for (size_t i = 0; i < careerNames.size() && i < 4; ++i) menuRow(c, 260 + float(i) * 60, careerNames[i].c_str(), int(i) == careerCursor);
        lobbyTextCentered(c, kScreenW * 0.5f, 600, 1.5f, kDim, "Cima / Baixo: escolher    Enter: começar    Esc: voltar");
        break;
    }
    if (!message.empty()) lobbyTextCentered(c, kScreenW * 0.5f, 650, 1.8f, kBad, message);
    c.end();
}
