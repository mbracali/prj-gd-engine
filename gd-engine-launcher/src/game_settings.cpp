// SPDX-License-Identifier: LicenseRef-GDE-PolyForm-NC-1.0.0-plus-terms
// Guitar Dream Engine, https://github.com/mbracali/prj-gd-engine. See LICENSE and LICENSE-ADDITIONAL-TERMS.md.
#include "game_settings.h"

#include <SDL3/SDL.h>

#include <cctype>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <memory>
#include <sstream>
#include <utility>

namespace fs = std::filesystem;

namespace game_settings {

namespace {

// The shape of a game's enhanced.json (see game_settings.h).
enum class Shape { None, Flat, FlatFormat, Nested };

struct GameInfo {
    const char* id;
    const char* app;  // the game's pref folder name (its app_ids.h kPrefApp)
    Shape shape;
    int version;      // settings_version / version a new file starts at (0: none)
    std::vector<const char*> res;  // its internal_res values (enhancedChoices / port_settings.cpp)
    bool local;       // offers "local" (its own OpenGL renderer)
};

// Every value below is the game's own (its enhanced_panel.cpp /
// port_settings.cpp / app.cpp choice lists): a value the game would drop is
// never offered.
const std::vector<GameInfo>& games() {
    static const std::vector<GameInfo> g = {
        {"gd-game-01", "gd01", Shape::Flat, 3, {"448", "480", "720", "800", "900", "1080", "1440", "2160"}, true},
        {"gd-game-02", "gd02", Shape::FlatFormat, 3, {"0", "448", "480", "720", "800", "900", "1080", "1440", "2160"}, true},
        {"gd-game-03", "gd03", Shape::FlatFormat, 3, {"0", "448", "480", "720", "800", "900", "1080", "1440", "2160"}, true},
        {"gd-game-04", "gd04", Shape::Nested, 4, {"0", "720", "800", "900", "1080", "1440", "2160"}, true},
        {"gd-game-05", "gd05", Shape::FlatFormat, 0, {"0", "448", "480", "720", "800", "900", "1080", "1440", "2160"}, false},
        {"gd-game-06", "gd06", Shape::Nested, 4, {"0", "720", "800", "900", "1080", "1440", "2160"}, true},
        {"gd-game-07", "gd07", Shape::Nested, 4, {"0", "720", "800", "900", "1080", "1440", "2160"}, true},
        {"gd-game-10", "gd10", Shape::Nested, 4, {"0", "720", "800", "900", "1080", "1440", "2160"}, true},
        {"gd-game-15", "gd15", Shape::Nested, 4, {"0", "720", "800", "900", "1080", "1440", "2160"}, true},
    };
    return g;
}

const GameInfo* find(const std::string& id) {
    for (const GameInfo& g : games())
        if (id == g.id) return &g;
    return nullptr;
}

// ---- A small JSON tree that keeps the file as the game wrote it: key order,
// number spellings and string escapes are kept verbatim. ----

struct Value {
    enum class Type { Null, Bool, Number, String, Array, Object } type = Type::Null;
    std::string raw;  // Bool / Number / Null: the literal; String: the text between the quotes, escapes as written
    std::vector<std::pair<std::string, Value>> members;  // Object (key as written between its quotes)
    std::vector<Value> items;                            // Array

    Value* member(const std::string& key) {
        for (auto& [k, v] : members)
            if (k == key) return &v;
        return nullptr;
    }
    void set(const std::string& key, Value v) {
        if (Value* m = member(key)) *m = std::move(v);
        else members.emplace_back(key, std::move(v));
    }
    void remove(const std::string& key) {
        for (auto it = members.begin(); it != members.end(); ++it)
            if (it->first == key) {
                members.erase(it);
                return;
            }
    }
    static Value string(const std::string& s) {  // s: plain characters, no quotes or backslashes (ids and numbers)
        Value v;
        v.type = Type::String, v.raw = s;
        return v;
    }
    static Value number(int n) {
        Value v;
        v.type = Type::Number, v.raw = std::to_string(n);
        return v;
    }
    static Value object() {
        Value v;
        v.type = Type::Object;
        return v;
    }
};

class Parser {
public:
    explicit Parser(const std::string& s) : s_(s) {}
    bool parse(Value& out, std::string& error) {
        if (!value(out, 0) || (ws(), i_ != s_.size())) {
            error = "not valid JSON near byte " + std::to_string(i_);
            return false;
        }
        return true;
    }

private:
    const std::string& s_;
    size_t i_ = 0;
    void ws() {
        while (i_ < s_.size() && (s_[i_] == ' ' || s_[i_] == '\t' || s_[i_] == '\n' || s_[i_] == '\r')) ++i_;
    }
    bool str(std::string& out) {
        if (i_ >= s_.size() || s_[i_] != '"') return false;
        const size_t start = ++i_;
        while (i_ < s_.size() && s_[i_] != '"') i_ += s_[i_] == '\\' ? 2 : 1;
        if (i_ >= s_.size()) return false;
        out = s_.substr(start, i_ - start);
        ++i_;
        return true;
    }
    bool value(Value& v, int depth) {
        if (depth > 64) return false;
        ws();
        if (i_ >= s_.size()) return false;
        const char c = s_[i_];
        if (c == '{') {
            v.type = Value::Type::Object;
            ++i_, ws();
            if (i_ < s_.size() && s_[i_] == '}') return ++i_, true;
            for (;;) {
                ws();
                std::string key;
                if (!str(key)) return false;
                ws();
                if (i_ >= s_.size() || s_[i_] != ':') return false;
                ++i_;
                Value m;
                if (!value(m, depth + 1)) return false;
                v.members.emplace_back(std::move(key), std::move(m));
                ws();
                if (i_ < s_.size() && s_[i_] == ',') {
                    ++i_;
                    continue;
                }
                if (i_ < s_.size() && s_[i_] == '}') return ++i_, true;
                return false;
            }
        }
        if (c == '[') {
            v.type = Value::Type::Array;
            ++i_, ws();
            if (i_ < s_.size() && s_[i_] == ']') return ++i_, true;
            for (;;) {
                Value m;
                if (!value(m, depth + 1)) return false;
                v.items.push_back(std::move(m));
                ws();
                if (i_ < s_.size() && s_[i_] == ',') {
                    ++i_;
                    continue;
                }
                if (i_ < s_.size() && s_[i_] == ']') return ++i_, true;
                return false;
            }
        }
        if (c == '"') return v.type = Value::Type::String, str(v.raw);
        const size_t start = i_;
        while (i_ < s_.size() && (std::isalnum(static_cast<unsigned char>(s_[i_])) || s_[i_] == '-' || s_[i_] == '+' || s_[i_] == '.'))
            ++i_;
        v.raw = s_.substr(start, i_ - start);
        if (v.raw == "true" || v.raw == "false") v.type = Value::Type::Bool;
        else if (v.raw == "null") v.type = Value::Type::Null;
        else if (!v.raw.empty() && (std::isdigit(static_cast<unsigned char>(v.raw[0])) || v.raw[0] == '-')) v.type = Value::Type::Number;
        else return false;
        return true;
    }
};

void dump(const Value& v, std::string& out, int indent) {
    const std::string pad(size_t(indent + 2), ' '), end(size_t(indent), ' ');
    switch (v.type) {
    case Value::Type::String: out += '"' + v.raw + '"'; break;
    case Value::Type::Object:
        if (v.members.empty()) {
            out += "{}";
            break;
        }
        out += "{\n";
        for (size_t i = 0; i < v.members.size(); ++i) {
            out += pad + '"' + v.members[i].first + "\": ";
            dump(v.members[i].second, out, indent + 2);
            out += i + 1 < v.members.size() ? ",\n" : "\n";
        }
        out += end + "}";
        break;
    case Value::Type::Array:
        if (v.items.empty()) {
            out += "[]";
            break;
        }
        out += "[\n";
        for (size_t i = 0; i < v.items.size(); ++i) {
            out += pad;
            dump(v.items[i], out, indent + 2);
            out += i + 1 < v.items.size() ? ",\n" : "\n";
        }
        out += end + "]";
        break;
    default: out += v.raw; break;
    }
}

// A new enhanced.json in the game's shape (what the game itself writes first).
Value fresh(const GameInfo& g) {
    Value root = Value::object();
    if (g.shape == Shape::FlatFormat) root.set("format", Value::string(std::string(g.app) + "-enhanced"));
    if (g.shape == Shape::Nested) {
        root.set("version", Value::number(g.version));
        root.set("settings", Value::object());
    } else if (g.version > 0) {
        root.set("settings_version", Value::number(g.version));
    }
    return root;
}

// The object that holds the settings (the root, or its "settings").
Value* settingsOf(const GameInfo& g, Value& root, bool create) {
    if (g.shape != Shape::Nested) return &root;
    Value* s = root.member("settings");
    if (s && s->type == Value::Type::Object) return s;
    if (!create) return nullptr;
    root.set("settings", Value::object());
    return root.member("settings");
}

bool plain(const std::string& s) {
    for (char c : s)
        if (!(std::isalnum(static_cast<unsigned char>(c)) || c == '_' || c == '-' || c == '.')) return false;
    return true;
}

std::string loadFile(const std::string& path, bool& exists) {
    std::ifstream f(fs::u8path(path), std::ios::binary);
    exists = bool(f);
    if (!f) return {};
    std::stringstream ss;
    ss << f.rdbuf();
    return ss.str();
}

}  // namespace

bool supported(const std::string& gameId) { return find(gameId) != nullptr; }

std::vector<Choice> apiChoices(const std::string& gameId) {
    std::vector<Choice> c = {{"", "Game default"}};
    const GameInfo* g = find(gameId);
    if (!g) return c;
    c.push_back({"vulkan", "Vulkan"});
    c.push_back({"sdl3", "SDL3 GPU"});
#ifndef __APPLE__
    c.push_back({"opengl3", "OpenGL3"});  // no OpenGL on macOS (engine-backend-guidelines.md rule 7)
#endif
    if (g->local) c.push_back({"local", "Local (OpenGL)"});
    return c;
}

std::vector<Choice> resolutionChoices(const std::string& gameId) {
    std::vector<Choice> c = {{"", "Game default"}};
    if (const GameInfo* g = find(gameId))
        for (const char* r : g->res) c.push_back({r, std::string(r) == "0" ? "Native" : std::string(r) + "p"});
    return c;
}

std::string label(const std::vector<Choice>& choices, const std::string& value) {
    for (const Choice& c : choices)
        if (c.value == value) return c.label;
    return value;
}

std::string settingsPath(const std::string& gameId) {
    const GameInfo* g = find(gameId);
    if (!g) return {};
    char* pref = SDL_GetPrefPath("gd-engine", g->app);
    std::string dir = pref ? pref : "";
    SDL_free(pref);
    if (dir.empty()) return {};
#ifdef __ANDROID__
    // SDL gives everyone the app's files/ folder there; each game module keeps
    // files/gd-engine/<game>/ (sdk/gd_module_shim.cpp, gd-engine-core paths.cpp).
    dir += std::string("gd-engine/") + g->app + "/";
#endif
    return dir + "enhanced.json";
}

std::string readText(const std::string& gameId, const std::string& json, const std::string& key) {
    const GameInfo* g = find(gameId);
    if (!g || json.empty()) return {};
    Value root;
    std::string error;
    if (!Parser(json).parse(root, error) || root.type != Value::Type::Object) return {};
    if (g->shape == Shape::FlatFormat) {
        const Value* f = root.member("format");
        if (!f || f->raw != std::string(g->app) + "-enhanced") return {};  // the game ignores such a file
    }
    Value* s = settingsOf(*g, root, false);
    if (!s) return {};
    const Value* v = s->member(key);
    if (!v) return {};
    if (v->type == Value::Type::String || v->type == Value::Type::Number) return v->raw;  // a number as an older file kept it
    return {};
}

bool writeText(const std::string& gameId, std::string& json, const std::string& key, const std::string& value,
               std::string& error) {
    const GameInfo* g = find(gameId);
    if (!g) return error = gameId + " has no graphics settings", false;
    if (!plain(value)) return error = "not a setting value: " + value, false;
    Value root;
    if (json.find_first_not_of(" \t\r\n") == std::string::npos) {
        root = fresh(*g);
    } else if (!Parser(json).parse(root, error)) {
        return false;
    } else if (root.type != Value::Type::Object) {
        return error = "not a settings file", false;
    }
    if (g->shape == Shape::FlatFormat) {
        // The game reads nothing from a file without its format; a file of
        // another shape is started again in the game's own.
        const Value* f = root.member("format");
        if (!f || f->raw != std::string(g->app) + "-enhanced") root = fresh(*g);
    }
    Value* s = settingsOf(*g, root, true);
    if (value.empty()) s->remove(key);
    else s->set(key, Value::string(value));
    json.clear();
    dump(root, json, 0);
    json += "\n";
    return true;
}

std::string read(const std::string& gameId, const std::string& path, const std::string& key) {
    bool exists = false;
    const std::string text = loadFile(path, exists);
    return exists ? readText(gameId, text, key) : std::string();
}

bool write(const std::string& gameId, const std::string& path, const std::string& key, const std::string& value,
           std::string& error) {
    if (path.empty()) return error = "no save folder for " + gameId, false;
    bool exists = false;
    std::string text = loadFile(path, exists);
    if (!exists && value.empty()) return true;  // nothing saved, nothing to remove
    if (!writeText(gameId, text, key, value, error)) return false;
    std::error_code ec;
    const fs::path p = fs::u8path(path);
    if (p.has_parent_path()) fs::create_directories(p.parent_path(), ec);
    const fs::path tmp = fs::u8path(path + ".tmp");
    {
        std::ofstream out(tmp, std::ios::binary | std::ios::trunc);
        if (!out) return error = "cannot write " + path, false;
        out << text;
        if (!out) return error = "cannot write " + path, false;
    }
    fs::rename(tmp, p, ec);
    if (ec) {
        fs::remove(tmp, ec);
        return error = "cannot write " + path, false;
    }
    return true;
}

int selfTest() {
    int fails = 0;
    auto check = [&](bool ok, const std::string& what) {
        std::printf("  [%s] %s\n", ok ? "ok" : "FAIL", what.c_str());
        if (!ok) ++fails;
    };
    const auto has = [](const std::string& hay, const std::string& needle) { return hay.find(needle) != std::string::npos; };
    std::string err;

    // Files as each game writes them (trimmed copies of real ones).
    struct Sample {
        const char* id;
        const char* json;
    };
    const Sample samples[] = {
        {"gd-game-01", "{\n  \"bloom\": \"original\",\n  \"fps_counter\": true,\n  \"graphics_backend\": \"vulkan\",\n"
                       "  \"internal_res\": \"1080\",\n  \"note_speed\": 1.25,\n  \"settings_version\": 3\n}\n"},
        {"gd-game-02", "{\n \"bloom\": \"none\",\n \"format\": \"gd02-enhanced\",\n \"graphics_backend\": \"vulkan\",\n"
                       " \"internal_res\": \"1080\",\n \"name\": \"Rock \\\"n\\\" roll\",\n \"settings_version\": 3\n}\n"},
        {"gd-game-03", "{\"format\":\"gd03-enhanced\",\"internal_res\":\"1080\",\"settings_version\":3,\"list\":[1,2,{}]}"},
        {"gd-game-04", "{\n  \"settings\": {\n    \"bloom\": \"original\",\n    \"graphics_backend\": \"vulkan\",\n"
                       "    \"internal_res\": \"1080\"\n  },\n  \"version\": 4\n}\n"},
        {"gd-game-05", "{\n \"format\": \"gd05-enhanced\",\n \"graphics_backend\": \"sdl3\",\n \"internal_res\": \"900\"\n}\n"},
        {"gd-game-06", "{\"settings\":{\"internal_res\":\"720\"},\"version\":4}"},
        {"gd-game-07", "{\"settings\":{\"graphics_backend\":\"local\",\"internal_res\":\"1440\"},\"version\":4}"},
        {"gd-game-10", "{\"settings\":{\"graphics_backend\":\"vulkan\"},\"version\":4}"},
        {"gd-game-15", "{\"settings\":{\"graphics_backend\":\"vulkan\"},\"version\":4}"},
    };
    for (const Sample& s : samples) {
        const std::string id = s.id;
        check(supported(id), id + ": supported");
        std::string j = s.json;
        // Every offered value is one the game accepts, and it reads back.
        for (const char* key : {"graphics_backend", "internal_res"}) {
            const auto choices = std::string(key) == "graphics_backend" ? apiChoices(id) : resolutionChoices(id);
            check(choices.size() > 2 && choices.front().value.empty(), id + ": " + key + " offers Game default and values");
            for (const Choice& c : choices) {
                std::string t = j;
                const bool ok = writeText(id, t, key, c.value, err);
                check(ok && readText(id, t, key) == c.value, id + ": " + key + " = '" + c.value + "' reads back");
            }
        }
        // Setting one key keeps every other one as the game wrote it.
        std::string t = j;
        writeText(id, t, "graphics_backend", "opengl3", err);
        writeText(id, t, "internal_res", "720", err);
        check(readText(id, t, "graphics_backend") == "opengl3" && readText(id, t, "internal_res") == "720", id + ": both set");
        const GameInfo* g = find(id);
        if (id == "gd-game-01")
            check(has(t, "\"fps_counter\": true") && has(t, "\"note_speed\": 1.25") && has(t, "\"settings_version\": 3"),
                  id + ": other keys, a bool and a number kept");
        if (id == "gd-game-02") check(has(t, "\"Rock \\\"n\\\" roll\"") && has(t, "\"format\": \"gd02-enhanced\""), id + ": escapes and format kept");
        if (id == "gd-game-03") check(has(t, "\"list\": [") && has(t, "\"settings_version\": 3"), id + ": an array kept");
        if (g->shape == Shape::Nested) {
            check(has(t, "\"version\": 4") && has(t, "\"settings\": {"), id + ": nested shape kept");
            // The keys sit inside "settings", never at the root.
            Value root;
            Parser(t).parse(root, err);
            check(!root.member("internal_res") && root.member("settings")->member("internal_res"), id + ": key inside settings");
        }
        // Game default removes the key.
        writeText(id, t, "graphics_backend", "", err);
        check(readText(id, t, "graphics_backend").empty() && !has(t, "graphics_backend"), id + ": Game default removes the key");
        // A file the game never wrote: made in the game's shape.
        std::string n;
        check(writeText(id, n, "graphics_backend", "local", err), id + ": new file");
        if (g->shape == Shape::FlatFormat) check(has(n, std::string("\"format\": \"") + g->app + "-enhanced\""), id + ": new file has the format");
        if (g->shape == Shape::Nested) check(has(n, "\"version\": 4"), id + ": new file is version 4");
        // A current settings version: the game keeps "local" (an older file's "local" becomes its default).
        if (g->shape == Shape::Flat || (g->shape == Shape::FlatFormat && g->version > 0))
            check(has(n, "\"settings_version\": " + std::to_string(g->version)), id + ": new file is at the current settings_version");
        check(readText(id, n, "graphics_backend") == "local", id + ": new file reads back");
    }
    check(!supported("gd-game-08"), "a game with no such settings is not offered");
    std::string bad = "{\"settings\": [";
    const std::string before = bad;
    check(!writeText("gd-game-04", bad, "internal_res", "720", err) && bad == before, "a broken file is left alone");
    std::string q = "{}";
    check(!writeText("gd-game-04", q, "internal_res", "7\"20", err), "a value with a quote is refused");
    check(label(apiChoices("gd-game-03"), "local") == "Local (OpenGL)" && label(resolutionChoices("gd-game-04"), "0") == "Native",
          "labels");
#ifdef __APPLE__
    check(label(apiChoices("gd-game-03"), "opengl3") == "opengl3", "macOS: no OpenGL3");
#endif
    check(label(apiChoices("gd-game-05"), "local") == "local", "gd05 offers no local renderer");

    // The file on disk: written, read back, removed; a missing file stays missing.
    const fs::path dir = fs::temp_directory_path() / ("gdul-graphics-selftest-" + std::to_string(SDL_GetTicksNS()));
    const std::string path = (dir / "gd04" / "enhanced.json").u8string();
    check(write("gd-game-04", path, "internal_res", "", err) && !fs::exists(dir), "Game default on no file writes nothing");
    check(write("gd-game-04", path, "graphics_backend", "opengl3", err) && read("gd-game-04", path, "graphics_backend") == "opengl3",
          "file: written and read back");
    check(write("gd-game-04", path, "internal_res", "900", err) && read("gd-game-04", path, "graphics_backend") == "opengl3" &&
              read("gd-game-04", path, "internal_res") == "900",
          "file: a second key kept the first");
    check(!fs::exists(path + ".tmp"), "file: no temporary left");
    std::error_code ec;
    fs::remove_all(dir, ec);
    const std::string real = settingsPath("gd-game-02");
    check(has(real, "gd02") && has(real, "enhanced.json"), "settings path: " + real);

    std::printf("graphics selftest: %s\n", fails ? "FAILED" : "passed");
    return fails ? 1 : 0;
}

}  // namespace game_settings
