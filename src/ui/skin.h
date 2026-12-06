// Visual skins. Every colour the UI uses comes from here; the style flag switches the
// procedurally rendered materials (photoreal module hardware vs. neon city).
#pragma once
#include <SDL.h>

enum SkinStyle { ST_HARDWARE, ST_NEON };

struct Skin {
    const char* name;
    SkinStyle style;
    SDL_Color bg;         // panel base
    SDL_Color panelHi;    // section rules / bevel light
    SDL_Color panelLo;    // header/footer strips, bevel shadow
    SDL_Color legend;     // main text (silkscreen)
    SDL_Color legendDim;  // secondary text
    SDL_Color accent;     // section headers, bank A
    SDL_Color accent2;    // bank B, morph B
    SDL_Color led;        // slider LED lit
    SDL_Color ledOff;     // unlit LED / tracks
    SDL_Color amber;      // octave-selector LED
    SDL_Color slot;       // slider slot
    SDL_Color pointer;    // knob pointer
    SDL_Color focus;      // focus outline
    SDL_Color screen;     // displays background
    SDL_Color trace;      // display traces
};

static const Skin kSkins[] = {
    // After the Synthetic Sound Labs 5U module: black anodised panel, white silkscreen,
    // black skirted knobs with brushed-aluminium caps, slider caps with green LEDs and
    // an amber LED on the octave selectors.
    {"SSL BLACK", ST_HARDWARE,
     {16, 16, 18, 255}, {200, 200, 204, 255}, {6, 6, 7, 255},
     {238, 238, 240, 255}, {150, 150, 156, 255}, {238, 238, 240, 255}, {238, 238, 240, 255},
     {90, 255, 110, 255}, {26, 60, 32, 255}, {255, 170, 40, 255}, {4, 4, 5, 255},
     {250, 250, 250, 255}, {255, 150, 30, 255}, {6, 14, 8, 255}, {110, 255, 140, 255}},
    // Neo-Tokyo: midnight indigo, magenta and cyan neon, skyline, perspective grid, scanlines.
    {"NEO-TOKYO", ST_NEON,
     {8, 5, 22, 255}, {90, 60, 190, 255}, {4, 2, 12, 255},
     {0, 236, 255, 255}, {150, 120, 230, 255}, {255, 40, 170, 255}, {0, 236, 255, 255},
     {255, 50, 180, 255}, {60, 12, 48, 255}, {255, 228, 0, 255}, {3, 2, 10, 255},
     {255, 255, 255, 255}, {255, 228, 0, 255}, {4, 2, 14, 255}, {0, 236, 255, 255}},
};
static const int kNumSkins = sizeof(kSkins) / sizeof(kSkins[0]);
