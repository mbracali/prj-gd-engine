// SPDX-License-Identifier: LicenseRef-GDE-PolyForm-NC-1.0.0-plus-terms
// Guitar Dream Engine, https://github.com/mbracali/prj-gd-engine. See LICENSE and LICENSE-ADDITIONAL-TERMS.md.
#include "audio/sfx.h"
#include "app/app.h"

#include <algorithm>
#include <cmath>
#include <cstdio>

#include "app/registry.h"
#include "render/font.h"
#include "settings/settings.h"

namespace gd00 {

namespace {

constexpr float kRepeatDelay = 0.38f, kRepeatRate = 0.075f;

bool isDirection(Action a) { return a == Action::Up || a == Action::Down || a == Action::Left || a == Action::Right; }

std::string joinPath(const char* base, const char* tail) {
    std::string s = base ? base : "";
    if (!s.empty() && s.back() != '/' && s.back() != '\\') s += '/';
    return s + tail;
}

}  // namespace

Color App::fretColor(Action a) {
    switch (a) {
        case Action::Confirm: return Color::hex(0x2fbf4a);
        case Action::Back: return Color::hex(0xe0332e);
        case Action::Gamepads: return Color::hex(0xf2c81f);
        case Action::Blue: return Color::hex(0x2f7fe0);
        case Action::Orange: return Color::hex(0xf27a1a);
        default: return Color::hex(0x8a8580);
    }
}

// ---------------------------------------------------------------- setup

bool App::initWindowAndDevice(std::string& error) {
    // The player's backend first, then the others: never a black screen.
    std::vector<std::string> order;
    std::string want = opt_.backend.empty() ? settings().get("graphics_backend") : opt_.backend;
    order.push_back(want);
    for (const char* b : {"vulkan", "sdl3", "opengl3"})
        if (want != b) order.push_back(b);

    for (const std::string& id : order) {
        rd::Backend b;
        if (!rd::parseBackend(id.c_str(), b) || !rd::backendCompiled(b)) continue;
        rd::prepareWindow(b, false);
        SDL_WindowFlags flags = rd::windowFlags(b) | SDL_WINDOW_RESIZABLE | SDL_WINDOW_HIGH_PIXEL_DENSITY | SDL_WINDOW_HIDDEN;
        window_ = SDL_CreateWindow("The Jam!", 1600, 900, flags);
        if (!window_) {
            SDL_Log("gd00: window for %s failed: %s", id.c_str(), SDL_GetError());
            continue;
        }
        rd::DeviceCreateInfo ci;
        ci.backend = b;
        ci.window = window_;
        ci.cacheDir = saveDir_;
        ci.presentMode = rd::PresentMode::Vsync;
        std::string err;
        device_ = rd::createDevice(ci, err);
        if (device_) {
            backendName_ = id;
            SDL_Log("gd00: graphics %s (%s %s, %s)", id.c_str(), device_->caps().api.c_str(),
                    device_->caps().version.c_str(), device_->caps().gpu.c_str());
            return true;
        }
        SDL_Log("gd00: %s failed: %s; trying the next backend", id.c_str(), err.c_str());
        SDL_DestroyWindow(window_);
        window_ = nullptr;
    }
    error = "no graphics backend could start";
    return false;
}

void App::applyWindowMode() {
    if (!window_ || opt_.hosted) return;  // the launcher owns its window's mode
    std::string mode = opt_.windowed ? "windowed" : settings().get("screen_mode");
    if (mode == "windowed") {
        SDL_SetWindowFullscreen(window_, false);
        SDL_SetWindowBordered(window_, true);
    } else if (mode == "borderless") {
        SDL_SetWindowFullscreenMode(window_, nullptr);  // desktop mode
        SDL_SetWindowFullscreen(window_, true);
    } else {
        // Exclusive: the display mode closest to the chosen resolution.
        SDL_DisplayID d = SDL_GetDisplayForWindow(window_);
        int h = settings().intValue("resolution", 1080);
        SDL_DisplayMode m;
        const SDL_DisplayMode* desk = SDL_GetDesktopDisplayMode(d);
        int w = desk ? int(float(h) * desk->w / std::max(1, desk->h)) : h * 16 / 9;
        if (desk && SDL_GetClosestFullscreenDisplayMode(d, w, h, desk->refresh_rate, true, &m))
            SDL_SetWindowFullscreenMode(window_, &m);
        else
            SDL_SetWindowFullscreenMode(window_, nullptr);
        SDL_SetWindowFullscreen(window_, true);
    }
}

void App::applyRenderSettings() {
    int h = settings().intValue("resolution", 1080);
    int ssaa = settings().get("antialiasing") == "ssaa" ? 2 : 1;
    frame_.configure(h, ssaa);
    const std::string& cap = settings().get("max_fps");
    if (device_) device_->setPresentMode(cap == "60" ? rd::PresentMode::Vsync : rd::PresentMode::Immediate);
}

PostParams App::postParams() const {
    const Settings& s = settings();
    PostParams p;
    p.time = time_;
    p.grain = s.strength("film_grain");
    p.chroma = s.strength("chromatic");
    p.bloom = s.strength("bloom");
    p.streaks = s.strength("light_streaks");
    p.sepia = s.get("color_grade") == "sepia" ? 0.85f : 0.f;
    p.cinematic = s.on("cinematic_color");
    p.fxaa = s.get("antialiasing") == "fxaa";
    p.bokehLevel = s.level("bokeh");
    p.vignette = 0.85f;
    return p;
}

// ---------------------------------------------------------------- screens

// Deferred: a screen may push or pop from its own update / onAction, while a
// loop runs over screens_ (changing the vector there crashed on mouse clicks).
void App::push(std::unique_ptr<Screen> s) { pendingPush_.push_back(std::move(s)); }

void App::pop() { ++pendingPops_; }

void App::applyScreenChanges() {
    for (; pendingPops_ > 0; --pendingPops_)
        if (screens_.size() > 1) screens_.pop_back();
    for (auto& s : pendingPush_) screens_.push_back(std::move(s));
    pendingPush_.clear();
    while (screens_.size() > 1 && screens_.back()->finished()) screens_.pop_back();
}

void App::post(std::function<void()> fn) {
    SDL_LockMutex(postMutex_);
    posted_.push_back(std::move(fn));
    SDL_UnlockMutex(postMutex_);
}

void App::send(Action a) {
    if (a == Action::None) return;
    if (Screen* t = top()) t->onAction(*this, a);
}

void App::rootBack() {
    escCount_ = (escTimer_ > 0) ? escCount_ + 1 : 1;
    escTimer_ = 1.6f;
    if (escCount_ >= 3) sfx(Sfx::Back), quit();
    else sfx(Sfx::Oops);  // press BACK again to quit
}

// ---------------------------------------------------------------- input

void App::openGamepad(SDL_JoystickID id) {
    if (SDL_Gamepad* p = SDL_OpenGamepad(id)) {
        pads_.push_back(p);
        SDL_Log("gd00: gamepad %s", SDL_GetGamepadName(p));
    }
}

void App::handleEvent(const SDL_Event& e) {
    auto press = [&](Action a) {
        pointer_.visible = false;
        pointerIdle_ = 99;
        if (isDirection(a)) {
            held_ = a;
            heldTime_ = 0, repeatTime_ = 0;
        }
        send(a);
    };
    auto release = [&](Action a) {
        if (a == held_) held_ = Action::None;
    };
    bool mouseOn = settings().on("mouse");
    switch (e.type) {
        case SDL_EVENT_QUIT: running_ = false; break;
        case SDL_EVENT_KEY_DOWN:
        case SDL_EVENT_KEY_UP: {
            if (e.type == SDL_EVENT_KEY_DOWN && e.key.repeat) break;  // own repeat
            Action a = Action::None;
            switch (e.key.key) {
                case SDLK_UP: case SDLK_W: a = Action::Up; break;
                case SDLK_DOWN: case SDLK_S: a = Action::Down; break;
                case SDLK_LEFT: case SDLK_A: a = Action::Left; break;
                case SDLK_RIGHT: case SDLK_D: a = Action::Right; break;
                case SDLK_RETURN: case SDLK_KP_ENTER: case SDLK_SPACE: a = Action::Confirm; break;
                case SDLK_ESCAPE: case SDLK_BACKSPACE: case SDLK_AC_BACK: a = Action::Back; break;
                case SDLK_F2: case SDLK_Y: a = Action::Gamepads; break;
                case SDLK_TAB: case SDLK_X: a = Action::Blue; break;
                case SDLK_Q: a = Action::Orange; break;
                default: break;
            }
            if (a != Action::None) (e.type == SDL_EVENT_KEY_DOWN) ? press(a) : release(a);
            break;
        }
        case SDL_EVENT_GAMEPAD_ADDED: openGamepad(e.gdevice.which); break;
        case SDL_EVENT_GAMEPAD_REMOVED:
            for (size_t i = 0; i < pads_.size(); ++i)
                if (SDL_GetGamepadID(pads_[i]) == e.gdevice.which) {
                    SDL_CloseGamepad(pads_[i]);
                    pads_.erase(pads_.begin() + long(i));
                    break;
                }
            break;
        case SDL_EVENT_GAMEPAD_BUTTON_DOWN:
        case SDL_EVENT_GAMEPAD_BUTTON_UP: {
            Action a = Action::None;
            switch (e.gbutton.button) {
                case SDL_GAMEPAD_BUTTON_DPAD_UP: a = Action::Up; break;
                case SDL_GAMEPAD_BUTTON_DPAD_DOWN: a = Action::Down; break;
                case SDL_GAMEPAD_BUTTON_DPAD_LEFT: a = Action::Left; break;
                case SDL_GAMEPAD_BUTTON_DPAD_RIGHT: a = Action::Right; break;
                case SDL_GAMEPAD_BUTTON_SOUTH: a = Action::Confirm; break;
                case SDL_GAMEPAD_BUTTON_EAST: a = Action::Back; break;
                case SDL_GAMEPAD_BUTTON_NORTH: a = Action::Gamepads; break;
                case SDL_GAMEPAD_BUTTON_WEST: a = Action::Blue; break;
                case SDL_GAMEPAD_BUTTON_LEFT_SHOULDER: a = Action::Orange; break;
                case SDL_GAMEPAD_BUTTON_START: a = Action::Start; break;
                case SDL_GAMEPAD_BUTTON_BACK: a = Action::Back; break;
                default: break;
            }
            if (a != Action::None) (e.type == SDL_EVENT_GAMEPAD_BUTTON_DOWN) ? press(a) : release(a);
            break;
        }
        case SDL_EVENT_GAMEPAD_AXIS_MOTION: {
            // Left stick as a d-pad: press past half range, release below a third.
            static Action stickY = Action::None, stickX = Action::None;
            float v = e.gaxis.value / 32767.f;
            if (e.gaxis.axis == SDL_GAMEPAD_AXIS_LEFTY) {
                Action want = v < -0.5f ? Action::Up : v > 0.5f ? Action::Down : stickY;
                if (std::fabs(v) < 0.33f) want = Action::None;
                if (want != stickY) {
                    if (stickY != Action::None) release(stickY);
                    stickY = want;
                    if (want != Action::None) press(want);
                }
            } else if (e.gaxis.axis == SDL_GAMEPAD_AXIS_LEFTX) {
                Action want = v < -0.5f ? Action::Left : v > 0.5f ? Action::Right : stickX;
                if (std::fabs(v) < 0.33f) want = Action::None;
                if (want != stickX) {
                    if (stickX != Action::None) release(stickX);
                    stickX = want;
                    if (want != Action::None) press(want);
                }
            }
            break;
        }
        case SDL_EVENT_MOUSE_MOTION:
            if (!mouseOn || e.motion.which == SDL_TOUCH_MOUSEID) break;
            {
                int ww, wh;
                SDL_GetWindowSize(window_, &ww, &wh);
                float k = Gfx::kCanvasH / float(std::max(1, wh));
                pointer_.x = e.motion.x * k, pointer_.y = e.motion.y * k;
                pointer_.moved = pointer_.visible = true;
                pointer_.touch = false;
                pointerIdle_ = 0;
            }
            break;
        case SDL_EVENT_MOUSE_BUTTON_DOWN:
        case SDL_EVENT_MOUSE_BUTTON_UP:
            if (!mouseOn || e.button.which == SDL_TOUCH_MOUSEID) break;
            {
                int ww, wh;
                SDL_GetWindowSize(window_, &ww, &wh);
                float k = Gfx::kCanvasH / float(std::max(1, wh));
                pointer_.x = e.button.x * k, pointer_.y = e.button.y * k;
                pointer_.visible = true;
                pointerIdle_ = 0;
                if (e.button.button == SDL_BUTTON_LEFT) {
                    pointer_.down = e.type == SDL_EVENT_MOUSE_BUTTON_DOWN;
                    if (!pointer_.down) pointer_.clicked = true;  // click on release
                } else if (e.button.button == SDL_BUTTON_RIGHT && e.type == SDL_EVENT_MOUSE_BUTTON_UP) {
                    pointer_.rightClicked = true;
                }
            }
            break;
        case SDL_EVENT_MOUSE_WHEEL:
            if (!mouseOn) break;
            pointer_.wheel += e.wheel.y > 0 ? 1 : e.wheel.y < 0 ? -1 : 0;
            break;
        case SDL_EVENT_FINGER_DOWN:
        case SDL_EVENT_FINGER_UP:
        case SDL_EVENT_FINGER_MOTION:
            if (!settings().on("touch")) break;
            {
                int ww, wh;
                SDL_GetWindowSize(window_, &ww, &wh);
                pointer_.x = e.tfinger.x * float(ww) * Gfx::kCanvasH / float(std::max(1, wh));
                pointer_.y = e.tfinger.y * Gfx::kCanvasH;
                pointer_.touch = true;
                pointer_.visible = true;
                pointer_.moved = true;
                pointerIdle_ = 0;
                if (e.type == SDL_EVENT_FINGER_DOWN) pointer_.down = true;
                if (e.type == SDL_EVENT_FINGER_UP) {
                    pointer_.down = false;
                    pointer_.clicked = true;
                }
            }
            break;
        default: break;
    }
}

// ---------------------------------------------------------------- legend

void App::drawLegend(Gfx& g, const std::vector<LegendItem>& items, float x, float y) {
    Fonts& f = fonts();
    legendHits_.clear();
    const float h = 46, size = 30;
    for (const auto& it : items) {
        float tw = f.bold.measure(it.label, size, 0.04f);
        float w = 22 + 16 + tw + 20;
        bool hover = pointer_.visible && pointer_.x >= x && pointer_.x <= x + w && pointer_.y >= y && pointer_.y <= y + h;
        g.roundRect(x, y, w, h, 8, Color(0.06f, 0.055f, 0.05f, hover ? 0.92f : 0.7f));
        if (hover) g.roundRectOutline(x, y, w, h, 8, 2, Color::hex(0xf28a2e, 0.8f));
        Color fc = fretColor(it.action);
        g.glow(x + 12, y + 9, 12, h - 18, 4, 10, fc.alpha(0.45f));
        g.roundRect(x + 12, y + 9, 12, h - 18, 4, fc);
        TextStyle st;
        st.size = size, st.tracking = 0.04f, st.align = kLeft | kMiddle;
        st.color = Color(0.93f, 0.91f, 0.87f, 1);
        f.bold.draw(g, it.label, x + 38, y + h * 0.5f, st);
        legendHits_.push_back({x, y, w, h, it.action});
        x += w + 14;
    }
}

// ---------------------------------------------------------------- touch pad

// Shown when touch controls are on and the player is on a handheld or has
// touched the screen in the last 30 s; the legend pills stay touchable too.
bool App::touchPadVisible() const {
    if (!settings().on("touch")) return false;
    return Settings::handheldOrMobile() || time_ - lastTouch_ < 30;
}

void App::touchPadRects(LegendHit out[4]) const {
    const float b = 74, cx = gfx_.canvasW() * 0.5f + 90, cy = Gfx::kCanvasH - 170;
    out[0] = {cx - b * 0.5f, cy - b * 1.5f, b, b, Action::Up};
    out[1] = {cx - b * 0.5f, cy + b * 0.5f, b, b, Action::Down};
    out[2] = {cx - b * 1.5f, cy - b * 0.5f, b, b, Action::Left};
    out[3] = {cx + b * 0.5f, cy - b * 0.5f, b, b, Action::Right};
}

// ---------------------------------------------------------------- frame

void App::drawOverlay(Gfx& g) {
    Fonts& f = fonts();
    if (touchPadVisible()) {
        LegendHit r[4];
        touchPadRects(r);
        static const char* icons[4] = {"keyboard_arrow_up", "keyboard_arrow_down", "keyboard_arrow_left",
                                       "keyboard_arrow_right"};
        for (int i = 0; i < 4; ++i) {
            bool down = pointer_.down && pointer_.touch && pointer_.x >= r[i].x && pointer_.x <= r[i].x + r[i].w &&
                        pointer_.y >= r[i].y && pointer_.y <= r[i].y + r[i].h;
            g.roundRect(r[i].x + 4, r[i].y + 4, r[i].w - 8, r[i].h - 8, 18,
                        down ? Color::hex(0xf27a1a, 0.85f) : Color(0.06f, 0.055f, 0.05f, 0.55f));
            g.roundRectOutline(r[i].x + 4, r[i].y + 4, r[i].w - 8, r[i].h - 8, 18, 2, Color(1, 1, 1, 0.25f));
            TextStyle st;
            st.size = 56, st.align = kCenter | kMiddle, st.color = Color(1, 1, 1, 0.85f);
            f.icons.draw(g, f.icon(icons[i]), r[i].x + r[i].w * 0.5f, r[i].y + r[i].h * 0.5f, st);
        }
    }
    if (settings().on("fps_counter")) {
        char buf[32];
        std::snprintf(buf, sizeof buf, "%.0f FPS", double(fps_));
        TextStyle st;
        st.size = 22, st.align = kLeft | kBaseline, st.color = Color(0, 0, 0, 0.75f);
        f.body.draw(g, buf, 13, g.canvasH() - 11, st);
        st.color = Color(1, 1, 1, 0.92f);
        f.body.draw(g, buf, 12, g.canvasH() - 12, st);
    }
    if (escTimer_ > 0 && escCount_ > 0 && escCount_ < 3) {
        char buf[64];
        std::snprintf(buf, sizeof buf, "Press BACK %d more time%s to quit", 3 - escCount_, escCount_ == 2 ? "" : "s");
        TextStyle st;
        st.size = 30, st.align = kCenter | kMiddle, st.color = Color(1, 1, 1, std::min(1.f, escTimer_ * 2));
        float w = f.bold.measure(buf, 30) + 60;
        g.roundRect(g.canvasW() * 0.5f - w * 0.5f, 40, w, 56, 12, Color(0, 0, 0, 0.7f * std::min(1.f, escTimer_ * 2)));
        f.bold.draw(g, buf, g.canvasW() * 0.5f, 68, st);
    }
}

void App::frame(float dt) {
    time_ += dt;
    // posted work
    std::vector<std::function<void()>> work;
    SDL_LockMutex(postMutex_);
    work.swap(posted_);
    SDL_UnlockMutex(postMutex_);
    for (auto& w : work) w();

    if (escTimer_ > 0) escTimer_ -= dt;
    // held-direction repeat
    if (held_ != Action::None) {
        heldTime_ += dt;
        if (heldTime_ > kRepeatDelay) {
            repeatTime_ += dt;
            while (repeatTime_ >= kRepeatRate) {
                repeatTime_ -= kRepeatRate;
                send(held_);
            }
        }
    }
    // pointer: hide after 3 s still
    pointerIdle_ += dt;
    if (pointerIdle_ > 3 && !pointer_.touch) pointer_.visible = false;
    SDL_SetWindowRelativeMouseMode(window_, false);
    if (pointer_.visible) SDL_ShowCursor(); else SDL_HideCursor();
    if (pointer_.touch && (pointer_.clicked || pointer_.down)) lastTouch_ = time_;
    // the touch pad, then legend clicks (they belong to the top screen)
    if (pointer_.clicked && pointer_.touch && touchPadVisible()) {
        LegendHit r[4];
        touchPadRects(r);
        for (const auto& h : r)
            if (pointer_.x >= h.x && pointer_.x <= h.x + h.w && pointer_.y >= h.y && pointer_.y <= h.y + h.h) {
                pointer_.clicked = false;
                send(h.a);
            }
    }
    if (pointer_.clicked)
        for (const auto& h : legendHits_)
            if (pointer_.x >= h.x && pointer_.x <= h.x + h.w && pointer_.y >= h.y && pointer_.y <= h.y + h.h) {
                pointer_.clicked = false;
                send(h.a);
                break;
            }
    if (pointer_.rightClicked) send(Action::Back);
    if (pointer_.wheel) {
        Action a = pointer_.wheel > 0 ? Action::Up : Action::Down;
        for (int i = 0; i < std::abs(pointer_.wheel); ++i) send(a);
    }

    applyScreenChanges();
    for (size_t i = 0; i < screens_.size(); ++i) screens_[i]->update(*this, dt);
    applyScreenChanges();
    for (size_t i = 0; i < screens_.size(); ++i) screens_[i]->prepare(*this);
    fonts().upload(gfx_);

    // the FPS counter, every 0.5 s
    fpsAccum_ += dt;
    ++fpsFrames_;
    if (fpsAccum_ >= 0.5f) {
        fps_ = float(fpsFrames_) / fpsAccum_;
        fpsAccum_ = 0, fpsFrames_ = 0;
    }

    if (!opt_.shotPath.empty() && !shotDone_ && time_ >= opt_.shotDelay) {
        frame_.requestShot(opt_.shotPath);
        shotDone_ = true;
    }
    frame_.render(
        postParams(),
        [&](Gfx& g) {
            if (drawBackground) drawBackground(g);
        },
        [&](Gfx& g) {
            size_t first = 0;
            for (size_t i = 0; i < screens_.size(); ++i)
                if (screens_[i]->opaque()) first = i;
            for (size_t i = first; i < screens_.size(); ++i) screens_[i]->draw(*this, g);
            if (Screen* t = top()) drawLegend(g, t->legend(), 64, g.canvasH() - 92);
        },
        [&](Gfx& g) { drawOverlay(g); });
    if (shotDone_ && frame_.shotWritten()) running_ = false;
    pointer_.moved = pointer_.clicked = pointer_.rightClicked = false;
    pointer_.wheel = 0;
}

// ---------------------------------------------------------------- run

int App::run(const LaunchOptions& opt) {
    opt_ = opt;
    if (opt.selftest) return runSelfTests() ? 0 : 1;

    if (!SDL_Init(SDL_INIT_VIDEO | SDL_INIT_GAMEPAD | SDL_INIT_EVENTS)) {
        SDL_Log("gd00: SDL_Init failed: %s", SDL_GetError());
        return 1;
    }
    postMutex_ = SDL_CreateMutex();
    resDir_ = opt.resDir.empty() ? joinPath(SDL_GetBasePath(), "res") : opt.resDir;
    if (char* pref = SDL_GetPrefPath("gd-engine", "gd00")) {
        saveDir_ = pref;
        SDL_free(pref);
    }
    settings().load(saveDir_);

    std::string err;
    if (!initWindowAndDevice(err) || !gfx_.init(device_.get(), err) || !frame_.init(device_.get(), &gfx_, err) ||
        !fonts().load(gfx_, resDir_, err)) {
        SDL_Log("gd00: startup failed: %s", err.c_str());
        SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, "The Jam!", err.c_str(), window_);
        return 1;
    }
    applyRenderSettings();
    applyWindowMode();
    SDL_ShowWindow(window_);
    settings().onChange([this](const std::string& key) {
        if (key == "*" || key == "resolution" || key == "antialiasing" || key == "max_fps") applyRenderSettings();
        if (key == "*" || key == "screen_mode" || key == "resolution") applyWindowMode();
    });

    // The main menu (with the background and the widgets) is the root screen.
    push(makeMainMenu(*this));
    if (!opt.walk.empty()) startWalk(*this, opt.walk);

    uint64_t last = SDL_GetPerformanceCounter();
    const double freq = double(SDL_GetPerformanceFrequency());
    while (running_) {
        SDL_Event e;
        while (SDL_PollEvent(&e)) handleEvent(e);
        uint64_t now = SDL_GetPerformanceCounter();
        float dt = float(double(now - last) / freq);
        last = now;
        dt = std::min(dt, 0.1f);
        updateWalk(*this, dt);
        frame(dt);
        // FPS cap (vsync handles 60 on most displays; this caps the rest)
        const std::string& cap = settings().get("max_fps");
        int fpsCap = cap == "unlimited" ? 0 : settings().intValue("max_fps", 60);
        if (fpsCap > 0) {
            double target = 1.0 / fpsCap;
            double spent = double(SDL_GetPerformanceCounter() - now) / freq;
            if (spent < target) SDL_DelayPrecise(uint64_t((target - spent) * 1e9));
        }
    }

    pendingPush_.clear();
    screens_.clear();
    drawBackground = nullptr;
    settings().clearListeners();
    shutdownServices(*this);
    fonts().shutdown(gfx_);
    frame_.shutdown();
    gfx_.shutdown();
    device_.reset();
    for (SDL_Gamepad* p : pads_) SDL_CloseGamepad(p);
    pads_.clear();
    if (window_) SDL_DestroyWindow(window_);
    window_ = nullptr;
    SDL_DestroyMutex(postMutex_);
    SDL_Quit();
    return 0;
}

}  // namespace gd00
