// SPDX-License-Identifier: LicenseRef-GDE-PolyForm-NC-1.0.0-plus-terms
// Guitar Dream Engine, https://github.com/mbracali/prj-gd-engine. See LICENSE and LICENSE-ADDITIONAL-TERMS.md.
//
// padcapture: a guided "press every button" capture for docs/gamepad-profiles.md
// (wave 12, GDALL-084). For each step it asks for one input, waits, and prints
// which raw joystick buttons / axes / hats changed from rest and which SDL
// gamepad buttons / axes that is, so a profile's defaults come from data.
//
//   cc padcapture.c -o padcapture $(pkg-config --cflags --libs sdl3)
//   ./padcapture <name substring> [guitar|drums|pad] [seconds per step]
//   e.g. ./padcapture crkd guitar      ./padcapture harmonix guitar 3
#include <SDL3/SDL.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>

static const char* kGuitar[] = {"GREEN fret", "RED fret", "YELLOW fret", "BLUE fret", "ORANGE fret",
    "STRUM UP (hold)", "STRUM DOWN (hold)", "WHAMMY: push fully and hold", "TILT: lift the neck up and hold",
    "START", "SELECT / BACK / Star Power button", "GUIDE (Xbox button)",
    "PICKUP / EFFECT switch: move it to the next position", "PICKUP / EFFECT switch: next position again",
    "SMALL GREEN solo fret (Rock Band guitars; else skip)", "SMALL RED solo fret", "SMALL YELLOW solo fret",
    "SMALL BLUE solo fret", "SMALL ORANGE solo fret", "D-PAD LEFT (if any)", "D-PAD RIGHT (if any)", NULL};
static const char* kDrums[] = {"RED pad", "YELLOW pad", "BLUE pad", "GREEN pad", "KICK pedal",
    "YELLOW cymbal (if any)", "BLUE cymbal (if any)", "GREEN cymbal (if any)", "second KICK (if any)",
    "START", "SELECT / BACK", NULL};
static const char* kPad[] = {"A / Cross", "B / Circle", "X / Square", "Y / Triangle", "LB", "RB", "LT fully", "RT fully",
    "D-PAD UP", "D-PAD DOWN", "D-PAD LEFT", "D-PAD RIGHT", "LEFT STICK full right", "RIGHT STICK full right",
    "LEFT STICK click", "RIGHT STICK click", "START", "BACK / SELECT", NULL};

static int has(const char* hay, const char* needle) {
    char a[256], b[64]; size_t i;
    for (i = 0; hay[i] && i < 255; ++i) a[i] = (char)tolower((unsigned char)hay[i]);
    a[i] = 0;
    for (i = 0; needle[i] && i < 63; ++i) b[i] = (char)tolower((unsigned char)needle[i]);
    b[i] = 0;
    return strstr(a, b) != NULL;
}

int main(int argc, char** argv) {
    if (argc < 2) { fprintf(stderr, "usage: %s <name substring> [guitar|drums|pad] [seconds]\n", argv[0]); return 2; }
    const char* kind = argc > 2 ? argv[2] : "guitar";
    const int secs = argc > 3 ? atoi(argv[3]) : 3;
    const char** steps = !strcmp(kind, "drums") ? kDrums : !strcmp(kind, "pad") ? kPad : kGuitar;
    SDL_SetHint(SDL_HINT_JOYSTICK_ALLOW_BACKGROUND_EVENTS, "1");
    if (!SDL_Init(SDL_INIT_GAMEPAD)) { fprintf(stderr, "SDL_Init: %s\n", SDL_GetError()); return 1; }
    SDL_Delay(400); SDL_PumpEvents();
    int n = 0; SDL_JoystickID* ids = SDL_GetJoysticks(&n); SDL_JoystickID pick = 0;
    for (int i = 0; i < n; ++i) {
        const char* nm = SDL_GetJoystickNameForID(ids[i]); const char* path = SDL_GetJoystickPathForID(ids[i]);
        char usb[128] = "";
        if (path && !strncmp(path, "/dev/input/", 11)) {  // the USB product string (CRKD hides behind 045e:028e)
            char p[256]; snprintf(p, sizeof p, "/sys/class/input/%s/device", path + 11);
            for (int up = 0; up < 8; ++up) {
                char f[320]; snprintf(f, sizeof f, "%s/idVendor", p); FILE* t = fopen(f, "r");
                if (!t) { strncat(p, "/..", sizeof p - strlen(p) - 1); continue; } fclose(t);
                snprintf(f, sizeof f, "%s/product", p); t = fopen(f, "r");
                if (t) { if (fgets(usb, sizeof usb, t)) usb[strcspn(usb, "\n")] = 0; fclose(t); } break;
            }
        }
        printf("device %u: '%s' usb='%s' %04x:%04x\n", ids[i], nm ? nm : "", usb, SDL_GetJoystickVendorForID(ids[i]), SDL_GetJoystickProductForID(ids[i]));
        if (!pick && ((nm && has(nm, argv[1])) || has(usb, argv[1]))) pick = ids[i];
    }
    if (!pick) { fprintf(stderr, "no device matches '%s'\n", argv[1]); return 1; }
    SDL_Joystick* j = SDL_OpenJoystick(pick); SDL_Gamepad* g = SDL_IsGamepad(pick) ? SDL_OpenGamepad(pick) : NULL;
    const int nb = SDL_GetNumJoystickButtons(j), na = SDL_GetNumJoystickAxes(j), nh = SDL_GetNumJoystickHats(j);
    printf("\ncapturing '%s' (%d buttons, %d axes, %d hats). Leave it at rest now...\n", SDL_GetJoystickName(j), nb, na, nh);
    SDL_Delay(1500); SDL_UpdateJoysticks();
    Sint16 rest[32] = {0}; for (int a = 0; a < na && a < 32; ++a) rest[a] = SDL_GetJoystickAxis(j, a);
    for (int s = 0; steps[s]; ++s) {
        printf("\n>>> %s  (%d s; do nothing to skip)\n", steps[s], secs); fflush(stdout);
        int btn[64] = {0}, hat[8] = {0}; int amax[32] = {0}; Sint16 aval[32] = {0}; int gb[SDL_GAMEPAD_BUTTON_COUNT] = {0};
        Uint64 end = SDL_GetTicks() + (Uint64)secs * 1000;
        while (SDL_GetTicks() < end) {
            SDL_PumpEvents(); SDL_UpdateJoysticks();
            for (int b = 0; b < nb && b < 64; ++b) btn[b] |= SDL_GetJoystickButton(j, b);
            for (int h = 0; h < nh && h < 8; ++h) hat[h] |= SDL_GetJoystickHat(j, h);
            for (int a = 0; a < na && a < 32; ++a) { int v = SDL_GetJoystickAxis(j, a), d = abs(v - rest[a]); if (d > amax[a]) amax[a] = d, aval[a] = (Sint16)v; }
            if (g) for (int b = 0; b < SDL_GAMEPAD_BUTTON_COUNT; ++b) gb[b] |= SDL_GetGamepadButton(g, (SDL_GamepadButton)b);
            SDL_Delay(5);
        }
        printf("    raw:");
        int any = 0;
        for (int b = 0; b < nb && b < 64; ++b) if (btn[b]) printf(" button%d", b), any = 1;
        for (int h = 0; h < nh && h < 8; ++h) if (hat[h]) printf(" hat%d=0x%x", h, hat[h]), any = 1;
        for (int a = 0; a < na && a < 32; ++a) if (amax[a] > 8000) printf(" axis%d %d->%d", a, rest[a], aval[a]), any = 1;
        if (!any) printf(" (nothing)");
        if (g) { printf("\n    sdl gamepad:"); for (int b = 0; b < SDL_GAMEPAD_BUTTON_COUNT; ++b) if (gb[b]) printf(" %s", SDL_GetGamepadStringForButton((SDL_GamepadButton)b)); }
        printf("\n");
    }
    printf("\ndone.\n");
    SDL_Quit();
    return 0;
}
