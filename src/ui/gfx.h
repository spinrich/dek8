// Drawing layer over SDL_Renderer: primitives, bitmap text (crisp and smoothed atlases)
// and procedurally rendered sprites (knobs, LED glow, slider caps, panel textures).
#pragma once
#include <SDL.h>
#include <functional>
#include <string>

enum Align { AL_LEFT, AL_CENTER, AL_RIGHT };

struct Px { float r, g, b, a; };   // straight (non-premultiplied) colour, 0..1

struct Gfx {
    SDL_Renderer* r = nullptr;
    SDL_Texture* font = nullptr;        // 6x8 cells, nearest filtering (scale 1)
    SDL_Texture* fontSmooth = nullptr;  // 24x32 cells, stroked and filtered (scale > 1)

    bool init(SDL_Renderer* renderer);
    void shutdown();

    void color(SDL_Color c, Uint8 a = 255) { SDL_SetRenderDrawColor(r, c.r, c.g, c.b, a); }
    void fill(int x, int y, int w, int h) { SDL_Rect rc{x, y, w, h}; SDL_RenderFillRect(r, &rc); }
    void rect(int x, int y, int w, int h) { SDL_Rect rc{x, y, w, h}; SDL_RenderDrawRect(r, &rc); }
    void rectThick(int x, int y, int w, int h, int t) { for (int i = 0; i < t; i++) rect(x + i, y + i, w - 2 * i, h - 2 * i); }
    void line(int x0, int y0, int x1, int y1) { SDL_RenderDrawLine(r, x0, y0, x1, y1); }
    void lineThick(float x0, float y0, float x1, float y1, float t);
    void circleFill(int cx, int cy, int rad);
    void circle(int cx, int cy, int rad);
    // arc from angle a0 to a1 (radians, 0 = right, clockwise on screen), thickness t
    void arc(int cx, int cy, int rad, float a0, float a1, int t);
    void roundRect(int x, int y, int w, int h, int rad);
    void gradientV(int x, int y, int w, int h, SDL_Color top, SDL_Color bot, Uint8 a = 255);

    int textWidth(const std::string& s, float scale) const { return s.empty() ? 0 : (int)(s.size() * 6 * scale - scale); }
    void text(int x, int y, const std::string& s, float scale, SDL_Color c, Align al = AL_LEFT, Uint8 alpha = 255);

    // Render a sprite in software: f(x, y) is sampled ss*ss times per pixel (x, y in pixels).
    SDL_Texture* sprite(int w, int h, int ss, const std::function<Px(float, float)>& f);
    void blit(SDL_Texture* t, int x, int y, int w, int h, SDL_Color mod = {255, 255, 255, 255},
              Uint8 alpha = 255, bool additive = false);
    void blitCentered(SDL_Texture* t, int cx, int cy, int w, int h, SDL_Color mod = {255, 255, 255, 255},
                      Uint8 alpha = 255, bool additive = false) { blit(t, cx - w / 2, cy - h / 2, w, h, mod, alpha, additive); }
};

SDL_Color mix(SDL_Color a, SDL_Color b, float t);
SDL_Color scaleColor(SDL_Color a, float k);
