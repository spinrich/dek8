// UI drawing: procedural skin materials and every page's artwork.
#include "ui.h"
#include <cmath>
#include <cstdio>
#include <cstring>
#include <complex>
#include <algorithm>

static const int kW = 1024, kH = 768;
static const int kSlX0 = 340, kSlX1 = 1004;
static const char* const kPageNames[NUM_PAGES] = {"OSC", "FILTER", "ENV S+H", "LFO", "MATRIX", "VOICES",
                                                  "FX CHAIN", "DLY REV", "PRESETS"};
static const char* const kNoteNames[12] = {"C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"};

static std::string noteName(int n) {
    if (n < 0) return "--";
    char b[8];
    std::snprintf(b, sizeof b, "%s%d", kNoteNames[n % 12], n / 12 - 1);
    return b;
}

static inline float hashf(int x, int y) {
    unsigned h = (unsigned)x * 374761393u + (unsigned)y * 668265263u;
    h = (h ^ (h >> 13)) * 1274126177u;
    return ((h ^ (h >> 16)) & 0xFFFF) / 65535.f;
}
static inline float clamp01(float v) { return v < 0.f ? 0.f : (v > 1.f ? 1.f : v); }
static inline float sstep(float a, float b, float x) { float t = clamp01((x - a) / (b - a)); return t * t * (3.f - 2.f * t); }

// ======================================================================
// skin materials
// ======================================================================

void Ui::freeSkin() {
    SDL_Texture* ts[] = {panelTex, overlayTex, glowTex, capTex, screwTex, faderTex};
    for (SDL_Texture* t : ts) if (t) SDL_DestroyTexture(t);
    panelTex = overlayTex = glowTex = capTex = screwTex = faderTex = nullptr;
    for (auto& kv : knobTex) if (kv.second) SDL_DestroyTexture(kv.second);
    knobTex.clear();
}

void Ui::buildSkin() {
    freeSkin();
    builtSkin = skin;
    if (!neon()) {
        // black anodised aluminium: fine grain, a faint satin sheen
        panelTex = g.sprite(kW, kH, 1, [&](float x, float y) {
            float grain = (hashf((int)x, (int)y) - 0.5f) * 0.035f + (hashf((int)x / 3, (int)y) - 0.5f) * 0.02f;
            float sheen = 0.035f * std::exp(-((x - 300.f) * (x - 300.f)) / 200000.f) * (1.f - y / kH);
            float v = 0.062f + grain + sheen;
            return Px{v, v, v * 1.06f, 1.f};
        });
        capTex = g.sprite(34, 20, 3, [&](float x, float y) {
            float u = x / 34.f, v = y / 20.f;
            float edge = std::min(std::min(u, 1.f - u) * 34.f, std::min(v, 1.f - v) * 20.f);
            if (edge < 0.f) return Px{0, 0, 0, 0};
            float base = 0.10f - 0.05f * v;
            if (edge < 1.6f) base = v < 0.5f ? 0.28f : 0.02f;        // bevel: lit top, shadowed bottom
            if (u > 0.2f && u < 0.8f && v > 0.32f && v < 0.68f) base = 0.02f;   // LED window
            float spec = 0.12f * std::exp(-(v - 0.18f) * (v - 0.18f) * 120.f);
            return Px{base + spec, base + spec, base + spec, clamp01(edge)};
        });
        screwTex = g.sprite(16, 16, 3, [&](float x, float y) {
            float dx = x - 8.f, dy = y - 8.f, d = std::sqrt(dx * dx + dy * dy);
            if (d > 7.2f) return Px{0, 0, 0, clamp01((8.f - d) / 0.8f) * 0.6f};
            float l = clamp01(0.5f - (dx + dy) / 14.f);
            float v = 0.10f + 0.22f * l;
            if ((std::fabs(dx - dy) < 1.1f || std::fabs(dx + dy) < 1.1f) && d < 5.f) v = 0.02f;   // cross slot
            return Px{v, v, v, 1.f};
        });
        faderTex = g.sprite(64, 46, 2, [&](float x, float y) {
            float u = x / 64.f, v = y / 46.f;
            float edge = std::min(std::min(u, 1.f - u) * 64.f, std::min(v, 1.f - v) * 46.f);
            if (edge < 0.f) return Px{0, 0, 0, 0};
            float base = 0.09f;
            float ridge = 0.5f + 0.5f * std::cos(x * 1.7f);
            if (u > 0.12f && u < 0.88f) base += 0.05f * ridge;           // grip ridges
            if (edge < 2.f) base = v < 0.5f ? 0.3f : 0.03f;
            if (std::fabs(u - 0.5f) < 0.025f) base = 0.92f;             // white centre line
            return Px{base, base, base, clamp01(edge)};
        });
    } else {
        // Neo-Tokyo night: gradient sky, striped sun, skyline with lit windows, grid floor
        panelTex = g.sprite(kW, kH, 1, [&](float x, float y) {
            const float hz = 330.f;
            Px c;
            if (y < hz) {
                float t = y / hz;
                c = {0.03f + 0.20f * t * t, 0.02f + 0.02f * t, 0.09f + 0.16f * t, 1.f};
                float dx = x - 512.f, dy = y - hz, d = std::sqrt(dx * dx + dy * dy);
                if (d < 150.f) {
                    float st = std::fmod(hz - y, 22.f);
                    bool cut = y > hz - 90.f && st < (hz - y) * 0.07f;
                    if (!cut) { float k = (hz - y) / 150.f; c = {1.f, 0.25f + 0.5f * k, 0.55f - 0.3f * k, 1.f}; }
                } else if (d < 190.f) {
                    float a = (190.f - d) / 40.f * 0.35f;
                    c.r += a; c.g += a * 0.2f; c.b += a * 0.4f;
                }
                // skyline
                int bx = (int)x / 37;
                float bh = 40.f + 120.f * hashf(bx, 7) * hashf(bx, 9);
                if (y > hz - bh && (std::abs((int)x - 512) > 140 || hashf(bx, 3) > 0.5f)) {
                    c = {0.02f, 0.01f, 0.05f, 1.f};
                    if (((int)x % 6) < 3 && ((int)y % 7) < 3 && hashf((int)x / 6, (int)y / 7) > 0.78f)
                        c = hashf((int)x / 6 + 1, (int)y / 7) > 0.5f ? Px{1.f, 0.85f, 0.4f, 1.f} : Px{0.f, 0.9f, 1.f, 1.f};
                }
            } else {
                float t = (y - hz) / (kH - hz);
                c = {0.05f, 0.01f, 0.09f, 1.f};
                float z = 1.f / (t + 0.04f);
                float gz = std::fabs(std::fmod(z * 3.f, 1.f) - 0.5f);
                float gx = std::fabs(std::fmod((x - 512.f) / (t + 0.04f) / 110.f + 100.5f, 1.f) - 0.5f);
                float line = std::max(gz < 0.08f ? 1.f : 0.f, gx < 0.02f + 0.02f * t ? 1.f : 0.f);
                float fade = 0.25f + 0.75f * t;
                c.r += line * 0.9f * fade; c.g += line * 0.12f * fade; c.b += line * 0.6f * fade;
            }
            return c;
        });
        overlayTex = g.sprite(kW, kH, 1, [&](float x, float y) {
            float a = ((int)y % 3 == 0) ? 0.22f : 0.f;
            float dx = (x - 512.f) / 512.f, dy = (y - 384.f) / 384.f;
            a += 0.35f * clamp01(dx * dx + dy * dy - 0.55f);
            return Px{0, 0, 0, clamp01(a)};
        });
        capTex = g.sprite(34, 20, 3, [&](float x, float y) {
            float u = x / 34.f, v = y / 20.f;
            float edge = std::min(std::min(u, 1.f - u) * 34.f, std::min(v, 1.f - v) * 20.f);
            if (edge < 0.f) return Px{0, 0, 0, 0};
            float k = edge < 2.f ? 1.f : 0.25f;
            return Px{1.f * k, 1.f * k, 1.f * k, clamp01(edge)};
        });
        faderTex = g.sprite(64, 46, 2, [&](float x, float y) {
            float u = x / 64.f, v = y / 46.f;
            float edge = std::min(std::min(u, 1.f - u) * 64.f, std::min(v, 1.f - v) * 46.f);
            if (edge < 0.f) return Px{0, 0, 0, 0};
            Px c{0.06f, 0.03f, 0.14f, 0.9f};
            if (edge < 2.5f) c = {0.f, 0.92f, 1.f, 1.f};
            if (std::fabs(u - 0.5f) < 0.03f) c = {1.f, 0.2f, 0.7f, 1.f};
            return c;
        });
    }
    glowTex = g.sprite(64, 64, 1, [](float x, float y) {
        float dx = (x - 32.f) / 32.f, dy = (y - 32.f) / 32.f;
        float d2 = dx * dx + dy * dy;
        return Px{1.f, 1.f, 1.f, clamp01(std::exp(-d2 * 5.f) - 0.007f)};
    });
}

SDL_Texture* Ui::knobSprite(int r) {
    auto it = knobTex.find(r);
    if (it != knobTex.end()) return it->second;
    int size = (int)std::ceil(r * 2.6f);
    float c = size * 0.5f, R = (float)r;
    const Skin s = S();
    SDL_Texture* t;
    if (!neon()) {
        const float lx = -0.6f, ly = -0.8f, lightAng = std::atan2(ly, lx);
        t = g.sprite(size, size, 3, [=](float x, float y) {
            float dx = x - c, dy = y - c;
            float d = std::sqrt(dx * dx + dy * dy) / R;
            if (d > 1.f) {   // soft drop shadow, light from the top left
                float sx = dx - 0.08f * R, sy = dy - 0.14f * R;
                float sd = std::sqrt(sx * sx + sy * sy) / R;
                float a = clamp01((1.18f - sd) / 0.22f) * 0.6f;
                float edgeA = clamp01((d - 1.f) * R);   // AA edge of the knob itself
                return Px{0, 0, 0, a * edgeA};
            }
            float ang = std::atan2(dy, dx);
            float nl = d > 0.001f ? -(dx * lx + dy * ly) / (d * R) : 0.f;   // facing the light
            float v;
            if (d > 0.72f) {           // knurled black skirt
                float k = 0.5f + 0.5f * std::cos(ang * 64.f);
                v = 0.055f + 0.035f * k;
                float bevel = sstep(0.86f, 1.f, d);
                v += (0.10f + 0.06f * k) * std::max(0.f, nl) * (0.35f + bevel);
                v -= 0.03f * std::max(0.f, -nl) * bevel;
                if (d < 0.76f) v *= 0.55f;
            } else if (d > 0.66f) {    // shadow gap under the cap
                v = 0.02f + 0.02f * std::max(0.f, nl);
            } else {                   // brushed aluminium cap with a conical highlight
                float ring = 0.025f * std::sin(d * R * 3.3f) + 0.015f * std::sin(d * R * 7.9f);
                float cone = 0.5f + 0.5f * std::cos(2.f * (ang - lightAng));
                v = 0.50f + 0.30f * cone * cone + ring - 0.12f * d;
                if (d > 0.58f) v += 0.22f * nl;
                v = clamp01(v);
            }
            return Px{v, v, v * 1.03f, 1.f};
        });
    } else {
        t = g.sprite(size, size, 2, [=](float x, float y) {
            float dx = x - c, dy = y - c;
            float d = std::sqrt(dx * dx + dy * dy) / R;
            if (d > 1.f) {
                float a = clamp01((1.3f - d) / 0.3f) * 0.45f;
                return Px{s.accent2.r / 255.f, s.accent2.g / 255.f, s.accent2.b / 255.f, a * a};
            }
            if (d > 0.86f) {
                float k = 1.f - std::fabs(d - 0.93f) / 0.07f;
                return Px{s.accent2.r / 255.f * (0.4f + 0.6f * k), s.accent2.g / 255.f * (0.4f + 0.6f * k),
                          s.accent2.b / 255.f * (0.4f + 0.6f * k), 1.f};
            }
            float hx = (dx + 0.35f * R) / R, hy = (dy + 0.4f * R) / R;
            float spec = 0.25f * std::exp(-(hx * hx * 6.f + hy * hy * 14.f));
            float v = 0.05f + 0.06f * (1.f - d);
            return Px{v * 0.8f + spec, v * 0.5f + spec, v * 1.8f + spec, 1.f};
        });
    }
    knobTex[r] = t;
    return t;
}

// ======================================================================
// primitives in the skin's material
// ======================================================================

void Ui::drawBackground() {
    if (panelTex) g.blit(panelTex, 0, 0, kW, kH);
    else { g.color(S().bg); g.fill(0, 0, kW, kH); }
}

void Ui::drawGlowText(int x, int y, const std::string& s, float scale, SDL_Color c, Align al) {
    if (neon()) {
        g.text(x - 1, y, s, scale, c, al, 70);
        g.text(x + 1, y, s, scale, c, al, 70);
        g.text(x, y - 1, s, scale, c, al, 70);
        g.text(x, y + 1, s, scale, c, al, 70);
    }
    g.text(x, y, s, scale, c, al);
}

void Ui::drawLed(int cx, int cy, int size, SDL_Color c, float bright) {
    bright = clamp01(bright);
    g.blitCentered(glowTex, cx, cy, size * 5, size * 5, c, (Uint8)(bright * 150), true);
    g.color(mix(S().ledOff, c, 0.25f + 0.75f * bright));
    g.fill(cx - size / 2, cy - size / 2, size, size);
    g.color(SDL_Color{255, 255, 255, 255}, (Uint8)(bright * 150));
    g.fill(cx - size / 4, cy - size / 4, std::max(1, size / 2), std::max(1, size / 3));
}

void Ui::drawPanel(int x, int y, int w, int h, const char* title, bool bankB) {
    const Skin& s = S();
    int tw = title && *title ? g.textWidth(title, 2.f) : 0;
    if (!neon()) {
        // silkscreened section outline with the title breaking the line
        g.color(s.panelHi, 70);
        g.line(x + 6, y + 10, x + 14, y + 10);
        g.line(x + 22 + tw + 8, y + 10, x + w - 6, y + 10);
        g.line(x + 6, y + 10, x + 6, y + h - 6);
        g.line(x + w - 6, y + 10, x + w - 6, y + h - 6);
        g.line(x + 6, y + h - 6, x + w - 6, y + h - 6);
        if (tw) g.text(x + 20, y + 3, title, 2.f, s.legend);
        if (w > 300 && screwTex) {
            g.blit(screwTex, x + w - 24, y + 2, 16, 16);
            g.blit(screwTex, x + w - 24, y + h - 22, 16, 16);
        }
    } else {
        SDL_Color edge = bankB ? s.accent2 : s.accent;
        g.color(SDL_Color{6, 3, 18, 255}, 200);
        g.fill(x + 4, y + 8, w - 8, h - 12);
        for (int k = 3; k >= 1; k--) { g.color(edge, 30); g.rectThick(x + 4 - k, y + 8 - k, w - 8 + 2 * k, h - 12 + 2 * k, 1); }
        g.color(edge, 230);
        g.rect(x + 4, y + 8, w - 8, h - 12);
        if (tw) {
            g.color(SDL_Color{6, 3, 18, 255}); g.fill(x + 14, y, tw + 12, 18);
            drawGlowText(x + 20, y + 2, title, 2.f, edge);
        }
    }
}

void Ui::drawScreen(int x, int y, int w, int h) {
    const Skin& s = S();
    if (!neon()) {
        g.color(SDL_Color{0, 0, 0, 255}); g.fill(x - 3, y - 3, w + 6, h + 6);
        g.color(SDL_Color{60, 60, 64, 255}); g.line(x - 3, y + h + 2, x + w + 2, y + h + 2); g.line(x + w + 2, y - 3, x + w + 2, y + h + 2);
        g.color(s.screen); g.fill(x, y, w, h);
        g.gradientV(x, y, w, std::min(h / 3, 40), SDL_Color{255, 255, 255, 255}, s.screen, 10);
    } else {
        g.color(s.screen, 235); g.fill(x, y, w, h);
        g.color(s.accent2, 60); g.rect(x - 2, y - 2, w + 4, h + 4);
        g.color(s.accent2, 200); g.rect(x, y, w, h);
    }
}

void Ui::drawFocus(int x, int y, int w, int h) {
    const Skin& s = S();
    Uint8 a = grabbed ? (Uint8)(150 + 105 * (0.5f + 0.5f * std::sin(time * 10.f))) : 255;
    g.color(s.focus, a);
    g.rectThick(x, y, w, h, 2);
    if (grabbed) {
        g.fill(x - 4, y - 4, 12, 4); g.fill(x - 4, y - 4, 4, 12);
        g.fill(x + w - 8, y + h, 12, 4); g.fill(x + w, y + h - 8, 4, 12);
    }
}

// ======================================================================
// controls
// ======================================================================

void Ui::drawKnob(const Ctrl& c, bool foc) {
    const Skin& s = S();
    int r = c.r;
    int cx = c.cx(), cy = c.y + 20 + r;
    const ParamInfo& pi = kParams[c.a];
    float v = dsp::clampf(norm(c), 0.f, 1.f);
    const float a0 = 0.75f * dsp::kPi, a1 = 2.25f * dsp::kPi;
    float av = a0 + (a1 - a0) * v;
    bool dim = (c.a == FLT_SLOPE && (int)T().p[FLT_TYPE] != FT_440);
    if (!neon()) {
        // printed scale: 11 ticks (0..10) like the module's knobs
        g.color(s.legend, dim ? 60 : 200);
        for (int t = 0; t <= 10; t++) {
            float a = a0 + (a1 - a0) * t / 10.f;
            float r0 = r + 4.f, r1 = r + (t % 5 == 0 ? 10.f : 7.f);
            g.line(cx + (int)(std::cos(a) * r0), cy + (int)(std::sin(a) * r0), cx + (int)(std::cos(a) * r1), cy + (int)(std::sin(a) * r1));
        }
        if (r >= 30) {
            for (int t = 0; t <= 10; t += 2) {
                float a = a0 + (a1 - a0) * t / 10.f;
                char n[4]; std::snprintf(n, sizeof n, "%d", t);
                g.text(cx + (int)(std::cos(a) * (r + 17)), cy + (int)(std::sin(a) * (r + 17)) - 4, n, 1.f, s.legendDim, AL_CENTER);
            }
        }
        int sz = (int)std::ceil(r * 2.6f);
        g.blitCentered(knobSprite(r), cx, cy, sz, sz);
        g.color(SDL_Color{0, 0, 0, 255}, 120);
        g.lineThick(cx + std::cos(av) * r * 0.70f + 1, cy + std::sin(av) * r * 0.70f + 1,
                    cx + std::cos(av) * (r - 2) + 1, cy + std::sin(av) * (r - 2) + 1, 3.f);
        g.color(s.pointer);
        g.lineThick(cx + std::cos(av) * r * 0.70f, cy + std::sin(av) * r * 0.70f,
                    cx + std::cos(av) * (r - 2), cy + std::sin(av) * (r - 2), 3.f);
    } else {
        float from = pi.min < 0.f ? 1.5f * dsp::kPi : a0;
        SDL_Color ac = isBankBParam(c.a) ? s.accent2 : s.accent;
        g.color(s.ledOff); g.arc(cx, cy, r + 7, a0, a1, 3);
        if (std::fabs(av - from) > 0.01f) {
            g.color(ac, 60); g.arc(cx, cy, r + 9, std::min(from, av), std::max(from, av), 7);
            g.color(ac); g.arc(cx, cy, r + 7, std::min(from, av), std::max(from, av), 3);
        }
        int sz = (int)std::ceil(r * 2.6f);
        g.blitCentered(knobSprite(r), cx, cy, sz, sz);
        g.color(s.accent, 90);
        g.lineThick(cx + std::cos(av) * r * 0.25f, cy + std::sin(av) * r * 0.25f, cx + std::cos(av) * (r - 3), cy + std::sin(av) * (r - 3), 6.f);
        g.color(s.pointer);
        g.lineThick(cx + std::cos(av) * r * 0.25f, cy + std::sin(av) * r * 0.25f, cx + std::cos(av) * (r - 3), cy + std::sin(av) * (r - 3), 2.f);
    }
    if (dim) { g.color(s.bg, 150); g.circleFill(cx, cy, r + 2); }
    float ls = r >= 20 ? 1.5f : 1.25f;
    // big hardware knobs carry a numbered scale: lift the legend clear of the "4" and "6"
    int ly = (!neon() && r >= 30) ? c.y - 14 : c.y;
    g.text(cx, ly, pi.label, ls, dim ? s.legendDim : s.legend, AL_CENTER);
    g.text(cx, cy + r + 12, formatParam(c.a, P(c.a).p[c.a]), ls, foc ? s.focus : s.legendDim, AL_CENTER);
    if (foc) drawFocus(c.x, c.y - 4, c.w, c.h + 6);
}

void Ui::drawSlider(const Ctrl& c, bool foc) {
    const Skin& s = S();
    int cx = c.cx();
    int top = c.y + 14, bot = c.y + c.h - 30;
    float v = T().sliders[c.a][c.b];
    // slot
    if (!neon()) {
        g.color(s.slot); g.fill(cx - 3, top - 6, 7, bot - top + 12);
        g.color(SDL_Color{70, 70, 74, 255}); g.line(cx + 4, top - 6, cx + 4, bot + 6);
        g.color(SDL_Color{0, 0, 0, 255}); g.line(cx - 4, top - 6, cx - 4, bot + 6);
    } else {
        g.color(c.a ? s.accent2 : s.accent, 90); g.fill(cx - 1, top - 4, 3, bot - top + 8);
    }
    // live (morphed + modulated) position
    const Monitor& m = synth->mon;
    int capW = std::max(10, std::min(34, c.w - 6)), capH = 20;
    if (c.b < m.liveSteps[c.a]) {
        float lv = m.liveSliders[c.a][c.b];
        if (std::fabs(lv - v) > 0.01f) {
            int ly2 = bot - (int)(lv * (bot - top));
            drawLed(cx + capW / 2 + 3, ly2, 3, neon() ? s.accent2 : s.led, 0.6f);
        }
    }
    // cap with LED
    int capY = bot - (int)(v * (bot - top)) - capH / 2;
    g.color(SDL_Color{0, 0, 0, 255}, 110); g.fill(cx - capW / 2 + 2, capY + 3, capW, capH);   // shadow
    SDL_Color capMod = neon() ? (c.a ? s.accent2 : s.accent) : SDL_Color{255, 255, 255, 255};
    g.blit(capTex, cx - capW / 2, capY, capW, capH, capMod);
    drawLed(cx, capY + capH / 2, std::max(4, capW / 3), s.led, 0.55f + 0.45f * v);
    char num[8];
    std::snprintf(num, sizeof num, "%d", c.b + 1);
    g.text(cx, bot + 14, num, c.w > 24 ? 1.5f : 1.f, foc ? s.focus : s.legendDim, AL_CENTER);
    if (foc) drawFocus(c.x + 1, c.y, c.w - 2, c.h);
}

void Ui::drawOctave(const Ctrl& c, bool foc) {
    const Skin& s = S();
    int cx = c.x + 30;
    int top = c.y + 18, bot = c.y + c.h - 18;
    g.text(c.x + c.w / 2 + 2, c.y - 14, "OCTAVE", 1.25f, s.legend, AL_CENTER);
    for (int i = 0; i <= 6; i++) {
        int y = bot - (bot - top) * i / 6;
        char n[4]; std::snprintf(n, sizeof n, "%+d", i - 3);
        if (i == 3) std::snprintf(n, sizeof n, "0");
        g.text(c.x + 2, y - 5, n, 1.25f, s.legendDim);
        g.color(s.legend, 150); g.line(cx - 9, y, cx - 5, y);
    }
    g.color(s.slot); g.fill(cx - 3, top - 6, 7, bot - top + 12);
    float v = norm(c);
    int capY = bot - (int)(v * (bot - top)) - 9;
    g.blit(capTex, cx - 12, capY, 24, 18, neon() ? s.accent : SDL_Color{255, 255, 255, 255});
    drawLed(cx, capY + 9, 6, s.amber, 1.f);
    if (foc) drawFocus(c.x, c.y, c.w, c.h);
}

void Ui::drawBox(const Ctrl& c, bool foc, const std::string& txt) {
    const Skin& s = S();
    if (c.label && *c.label && c.type != C_MODSRC && c.type != C_MODDST && c.type != C_MODAMT)
        g.text(c.x, c.y - 15, c.label, 1.5f, s.legend);
    drawScreen(c.x, c.y, c.w, c.h);
    float sc = g.textWidth(txt, 2.f) <= c.w - 12 ? 2.f : 1.5f;
    if (g.textWidth(txt, sc) > c.w - 8) sc = 1.25f;
    g.text(c.cx(), c.cy() - (int)(4 * sc), txt, sc, s.trace, AL_CENTER);
    if (foc) drawFocus(c.x - 4, c.y - 4, c.w + 8, c.h + 8);
}

void Ui::drawButtonCtrl(const Ctrl& c, bool foc, const std::string& txt, bool lit, bool ledOnly) {
    const Skin& s = S();
    if (!neon()) {
        g.color(SDL_Color{0, 0, 0, 255}); g.fill(c.x - 1, c.y - 1, c.w + 2, c.h + 3);
        g.gradientV(c.x, c.y, c.w, c.h, SDL_Color{44, 44, 48, 255}, SDL_Color{18, 18, 20, 255});
        g.color(SDL_Color{90, 90, 96, 255}); g.line(c.x, c.y, c.x + c.w - 1, c.y);
        drawLed(c.x + 12, c.cy(), 6, ledOnly ? s.led : s.led, lit ? 1.f : 0.f);
        g.text(c.cx() + 8, c.cy() - 6, txt, 1.5f, lit ? s.legend : s.legendDim, AL_CENTER);
    } else {
        SDL_Color ac = s.accent;
        if (lit) { g.color(ac, 200); g.fill(c.x, c.y, c.w, c.h); }
        else { g.color(SDL_Color{6, 3, 18, 255}, 220); g.fill(c.x, c.y, c.w, c.h); }
        g.color(ac, 70); g.rect(c.x - 2, c.y - 2, c.w + 4, c.h + 4);
        g.color(ac); g.rect(c.x, c.y, c.w, c.h);
        g.text(c.cx(), c.cy() - 6, txt, 1.5f, lit ? s.screen : s.legend, AL_CENTER);
    }
    if (foc) drawFocus(c.x - 4, c.y - 4, c.w + 8, c.h + 8);
}

void Ui::drawCtrl(const Ctrl& c, bool foc) {
    const Skin& s = S();
    switch (c.type) {
        case C_KNOB: drawKnob(c, foc); break;
        case C_SLIDER: drawSlider(c, foc); break;
        case C_OCTAVE: drawOctave(c, foc); break;
        case C_ENUM: case C_MODSRC: case C_MODDST: case C_SKIN: case C_SCALE: case C_ROOT: case C_SAVESLOT:
            drawBox(c, foc, valueText(c));
            break;
        case C_RADIO: {
            bool lit = (int)std::lround(P(c.a).p[c.a]) == c.b;
            bool na = c.a == FLT_RESP && c.b == 1 && ((int)T().p[FLT_TYPE] == FT_440 || (int)T().p[FLT_TYPE] == FT_Q150);
            drawButtonCtrl(c, foc, c.label, lit && !na);
            break;
        }
        case C_TOGGLE: {
            bool on = P(c.a).p[c.a] > 0.5f;
            std::string t = std::string(c.label);
            if (c.a != PAN_ON) t += on ? " ON" : " OFF";
            drawButtonCtrl(c, foc, t, on);
            break;
        }
        case C_TARGET: case C_FXFROM: case C_MPE: case C_USB: {
            g.text(c.x, c.y - 15, c.label, 1.5f, s.legend);
            drawButtonCtrl(c, foc, valueText(c), true);
            break;
        }
        case C_BUTTON: drawButtonCtrl(c, foc, valueText(c), false); break;
        case C_MODAMT: {
            float a = T().mod[c.a].amount;
            drawScreen(c.x, c.y, c.w, c.h);
            int mid = c.cx();
            int w = (int)(a * (c.w / 2 - 4));
            g.color(a >= 0 ? s.led : s.accent2, 170);
            int by = c.y + c.h - 13;   // depth bar along the bottom, value text above it
            g.color(s.ledOff); g.fill(c.x + 4, by, c.w - 8, 6);
            g.color(a >= 0 ? s.led : s.accent2, 220);
            if (w >= 0) g.fill(mid, by, w, 6); else g.fill(mid + w, by, -w, 6);
            g.color(s.legend); g.line(mid, by - 3, mid, by + 8);
            g.text(c.cx(), c.y + 9, valueText(c), 1.5f, s.legend, AL_CENTER);
            if (foc) drawFocus(c.x - 4, c.y - 4, c.w + 8, c.h + 8);
            break;
        }
        case C_FXSLOT: {
            static const int onParam[kNumFx] = {PRE_ON, FLG_ON, CHO_ON, DLY_ON, REV_ON};
            int id = (int)P(FX_ORDER1).p[FX_ORDER1 + c.a];
            bool on = P(onParam[id]).p[onParam[id]] > 0.5f;
            drawScreen(c.x, c.y, c.w, c.h);
            drawLed(c.x + 14, c.cy(), 7, s.led, on ? 1.f : 0.f);
            g.text(c.cx() + 8, c.cy() - 8, kFxNames[id], 2.f, on ? s.trace : s.legendDim, AL_CENTER);
            char n[8]; std::snprintf(n, sizeof n, "%d", c.a + 1);
            g.text(c.cx(), c.y - 16, n, 1.5f, s.legendDim, AL_CENTER);
            if (foc) drawFocus(c.x - 4, c.y - 4, c.w + 8, c.h + 8);
            break;
        }
        case C_NAME: {
            g.text(c.x, c.y - 15, c.label, 1.5f, s.legend);
            drawScreen(c.x, c.y, c.w, c.h);
            const char* nm = T().name;
            int n = (int)sizeof(T().name) - 1;
            for (int i = 0; i < n; i++) {
                int x = c.x + 10 + i * 18;
                char ch[2] = {i < (int)std::strlen(nm) ? nm[i] : ' ', 0};
                g.text(x, c.y + 12, ch, 2.f, s.trace);
                if (grabbed && foc && i == nameCursor) { g.color(s.focus); g.fill(x - 1, c.y + 30, 13, 3); }
            }
            if (foc) drawFocus(c.x - 4, c.y - 4, c.w + 8, c.h + 8);
            break;
        }
        case C_PRESET: {
            bool isA = c.a == presetA, isB = c.a == presetB;
            bool empty = bank->isEmpty[c.a];
            if (foc) { g.color(s.screen, 230); g.fill(c.x, c.y, c.w, c.h); }
            char idx[8];
            if (c.a < kNumFactory) std::snprintf(idx, sizeof idx, "%02d", c.a + 1);
            else std::snprintf(idx, sizeof idx, "U%02d", c.a - kNumFactory + 1);
            g.text(c.x + 4, c.y + 9, idx, 1.25f, s.legendDim);
            g.text(c.x + 36, c.y + 8, empty ? "-- EMPTY --" : bank->patches[c.a].name, 1.5f,
                   empty ? s.legendDim : (foc ? s.trace : s.legend));
            if (isA) { g.color(s.led); g.fill(c.x + c.w - 40, c.y + 5, 16, 19); g.text(c.x + c.w - 37, c.y + 9, "A", 1.5f, s.screen); }
            if (isB) { g.color(s.amber); g.fill(c.x + c.w - 20, c.y + 5, 16, 19); g.text(c.x + c.w - 17, c.y + 9, "B", 1.5f, s.screen); }
            if (foc) drawFocus(c.x, c.y, c.w, c.h);
            break;
        }
        case C_MORPH: {
            // DJ-style crossfader: a long slot, printed scale, a gripped cap
            g.text(c.x, c.y - 18, c.label, 2.f, s.legend);
            int x0 = c.x + 30, x1 = c.x + c.w - 30, my = c.y + c.h / 2;
            g.color(s.legend, 150);
            for (int t = 0; t <= 20; t++) {
                int x = x0 + (x1 - x0) * t / 20;
                int len = t % 5 == 0 ? 12 : 6;
                g.line(x, c.y + 2, x, c.y + 2 + len);
                g.line(x, c.y + c.h - 2 - len, x, c.y + c.h - 2);
            }
            g.text(c.x + 8, my - 8, "A", 2.f, s.led);
            g.text(c.x + c.w - 18, my - 8, "B", 2.f, s.amber);
            g.color(SDL_Color{0, 0, 0, 255}); g.fill(x0 - 4, my - 5, x1 - x0 + 8, 10);
            g.color(s.slot); g.fill(x0 - 3, my - 3, x1 - x0 + 6, 6);
            // the blended position actually heard (smoothed, includes the stick offset)
            int ex = x0 + (int)(synth->morphSmoothed() * (x1 - x0));
            g.color(mix(s.led, s.amber, synth->morphSmoothed()), 200);
            g.fill(std::min(x0, ex), my - 1, std::abs(ex - x0), 3);
            int px = x0 + (int)(synth->morph * (x1 - x0));
            g.color(SDL_Color{0, 0, 0, 255}, 120); g.fill(px - 30, my - 20, 64, 46);
            g.blit(faderTex, px - 32, my - 23, 64, 46);
            g.text(c.cx(), c.y + c.h + 10, valueText(c), 1.5f, s.legend, AL_CENTER);
            g.text(c.x, c.y + c.h + 10, synth->patchA.name, 1.5f, s.led);
            g.text(c.x + c.w, c.y + c.h + 10, synth->patchB.name, 1.5f, s.amber, AL_RIGHT);
            if (foc) drawFocus(c.x - 4, c.y - 4, c.w + 8, c.h + 8);
            break;
        }
    }
}

// ======================================================================
// displays
// ======================================================================

void Ui::drawBankScale(int x, int y, int w, int h) {
    const Skin& s = S();
    // the module's horizontal scale: +5 .. -5 across the whole bank
    for (int i = 0; i <= 10; i++) {
        int yy = y + h * i / 10;
        g.color(s.legend, i == 5 ? 150 : 80);
        g.line(x, yy, x + w, yy);
    }
}

void Ui::drawFilterGraph(int x, int y, int w, int h) {
    const Skin& s = S();
    drawScreen(x, y, w, h);
    g.color(s.legendDim, 50);
    for (int d = 1; d < 3; d++) { int gx = x + w * d / 3; g.line(gx, y, gx, y + h); }
    int zeroDb = y + h / 3;
    g.line(x, zeroDb, x + w, zeroDb);
    const Patch& p = T();
    int type = (int)p.p[FLT_TYPE], resp = (int)p.p[FLT_RESP];
    float fc = cutoffHz(p.p[FLT_CUTOFF]);
    float res = p.p[FLT_RES];
    float poles = p.p[FLT_SLOPE];
    auto mag = [&](float f) {
        std::complex<float> sj(0.f, f / fc);
        std::complex<float> H;
        if (type == FT_480 || type == FT_DELTA) {
            float damp = type == FT_480 ? 2.f * (0.707f * (1.f - res) + 0.004f) : 2.f * (1.f - res) + 0.02f;
            std::complex<float> den = sj * sj + damp * sj + 1.f;
            if (resp == 1) H = (type == FT_480 ? sj * sj : sj * damp) / den;
            else H = 1.f / den;
        } else {
            std::complex<float> G = 1.f / (1.f + sj);
            std::complex<float> G4 = G * G * G * G;
            float k = res * 4.f;
            if (type == FT_Q150) H = G4 / (1.f + k * G4);
            else {
                float w3 = poles < 3 ? poles - 2 : 4 - poles, w2 = poles < 3 ? 3 - poles : 0, w4 = poles > 3 ? poles - 3 : 0;
                std::complex<float> Hn = w2 * G * G + w3 * G * G * G + w4 * G4;
                H = Hn * (1.f + k * 0.22f) / (1.f + k * G4);
            }
        }
        return std::abs(H);
    };
    g.color(s.trace);
    int py = -1;
    for (int i = 0; i < w; i += 2) {
        float f = 20.f * std::pow(1000.f, (float)i / w);
        float db = 20.f * std::log10(std::max(1e-5f, mag(f)));
        int yy = zeroDb - (int)(db * h / 72.f);
        yy = std::max(y + 2, std::min(y + h - 2, yy));
        if (py >= 0) g.lineThick((float)(x + i - 2), (float)py, (float)(x + i), (float)yy, 2.f);
        py = yy;
    }
    int lx2 = x + (int)(std::min(1.f, synth->mon.liveCutoff) * w);
    g.color(s.amber, 200);
    g.line(lx2, y + 4, lx2, y + h - 4);
    g.text(x + 8, y + 8, kFilterNames[type], 1.5f, s.trace);
    g.text(x + w - 8, y + 8, formatParam(FLT_CUTOFF, p.p[FLT_CUTOFF]), 1.5f, s.trace, AL_RIGHT);
}

void Ui::drawEnvGraph(int x, int y, int w, int h, int base, float live) {
    const Skin& s = S();
    drawScreen(x, y, w, h);
    const Patch& p = T();
    float a = std::sqrt(envSeconds(p.p[base])), d = std::sqrt(envSeconds(p.p[base + 1]));
    float sus = p.p[base + 2], r = std::sqrt(envSeconds(p.p[base + 3]));
    float hold = 0.6f;
    float total = a + d + hold + r;
    float sx = (w - 16) / total;
    float x0 = (float)x + 8, yb = (float)(y + h - 8), yt = (float)(y + 8);
    float hh = yb - yt;
    float xa = x0 + a * sx, xd = xa + d * sx, xs = xd + hold * sx, xr = xs + r * sx;
    g.color(s.trace);
    g.lineThick(x0, yb, xa, yt, 2.f);
    g.lineThick(xa, yt, xd, yb - sus * hh, 2.f);
    g.lineThick(xd, yb - sus * hh, xs, yb - sus * hh, 2.f);
    g.lineThick(xs, yb - sus * hh, xr, yb, 2.f);
    g.color(s.amber, 160);
    int ly2 = (int)(yb - live * hh);
    g.line(x + 4, ly2, x + w - 4, ly2);
}

void Ui::drawLfoGraph(int x, int y, int w, int h, int k, float live) {
    const Skin& s = S();
    drawScreen(x, y, w, h);
    g.color(s.legendDim, 70);
    g.line(x, y + h / 2, x + w, y + h / 2);
    int base = LFO1_RATE + k * kLfoStride;
    const Patch& p = T();
    float shape = p.p[base + 1], pw = p.p[base + 2];
    bool stepped = p.p[base + 3] > 0.5f;
    dsp::Lfo l;
    l.rng = dsp::Rng(1234u + k);
    l.phase = 0.f;
    g.color(s.trace);
    int py = -1;
    const int pts = std::max(8, w / 2);
    for (int i = 0; i <= pts; i++) {
        float v = l.tick(i == 0 ? 0.f : 2.f / pts, shape, stepped, pw, 0.f);   // two cycles
        int xx = x + w * i / pts;
        int yy = y + h / 2 - (int)(v * (h / 2 - 6));
        if (py >= 0) g.line(xx - w / pts, py, xx, yy);
        py = yy;
    }
    int ly2 = y + h / 2 - (int)(live * (h / 2 - 6));
    drawLed(x + w - 10, ly2, 5, s.amber, 1.f);
}

void Ui::drawShGraph(int x, int y, int w, int h) {
    const Skin& s = S();
    drawScreen(x, y, w, h);
    g.color(s.legendDim, 70);
    g.line(x, y + h / 2, x + w, y + h / 2);
    g.color(s.trace);
    int py = -1;
    for (int i = 0; i < 256; i++) {
        float v = shHist[(shHistPos + i) & 255];
        int xx = x + 4 + (w - 8) * i / 255;
        int yy = y + h / 2 - (int)(dsp::clampf(v, -1.f, 1.f) * (h / 2 - 8));
        if (py >= 0) { g.line(xx - (w - 8) / 255 - 1, py, xx, py); g.line(xx, py, xx, yy); }
        py = yy;
    }
    char b[64];
    const EffectivePatch& e = synth->effective();
    std::snprintf(b, sizeof b, "IN %s  CLOCK %s", kShInputNames[(int)e.p[SH_INPUT]], kShSyncNames[(int)e.p[SH_SYNC]]);
    g.text(x + 10, y + 10, b, 1.5f, s.trace);
    std::snprintf(b, sizeof b, "%s %.0f BPM", synth->mon.clockActive ? "MIDI CLOCK" : "INTERNAL", synth->mon.bpm);
    g.text(x + w - 10, y + 10, b, 1.5f, s.legendDim, AL_RIGHT);
}

void Ui::drawStereoField(int x, int y, int w, int h) {
    const Skin& s = S();
    const Monitor& m = synth->mon;
    drawScreen(x, y, w, h);
    int midY = y + h / 2;
    int lx0 = x + 40, lx1 = x + w - 40;
    g.color(s.legendDim, 120);
    g.line(lx0, midY, lx1, midY);
    g.text(x + 14, midY - 8, "L", 2.f, s.legend);
    g.text(x + w - 26, midY - 8, "R", 2.f, s.legend);
    // the 70% limits
    for (int sgn = -1; sgn <= 1; sgn += 2) {
        int lim = lx0 + (int)((0.7f * sgn + 1.f) * 0.5f * (lx1 - lx0));
        g.color(s.amber, 120); g.line(lim, y + 8, lim, y + h - 8);
    }
    g.text(lx0 + (int)(0.15f * 0.5f * (lx1 - lx0)) , y + h - 18, "70%", 1.25f, s.amber, AL_CENTER);
    for (int i = 0; i < kNumVoices; i++) {
        float pan = m.voiceActive[i] ? m.voicePan[i] : (T().p[PAN_ON] > 0.5f ? T().p[PAN1 + i] : 0.f);
        int vx = lx0 + (int)((pan + 1.f) * 0.5f * (lx1 - lx0));
        int vy = y + 22 + i * ((h - 44) / 7);
        float lvl = m.voiceActive[i] ? m.voiceLevel[i] : 0.f;
        drawLed(vx, vy, 8 + (int)(lvl * 6), s.led, m.voiceActive[i] ? 0.3f + 0.7f * lvl : 0.f);
        char t[24]; std::snprintf(t, sizeof t, "%d", i + 1);
        g.text(vx - 22, vy - 6, t, 1.5f, s.legendDim);
        if (m.voiceActive[i]) {
            std::snprintf(t, sizeof t, "%s P%.0f", noteName(m.voiceNote[i]).c_str(), m.voicePressure[i] * 100.f);
            g.text(vx + 14, vy - 6, t, 1.25f, s.legend);
        }
    }
}

void Ui::drawScope(int x, int y, int w, int h) {
    const Skin& s = S();
    const Monitor& m = synth->mon;
    drawScreen(x, y, w, h);
    g.color(s.legendDim, 70);
    g.line(x, y + h / 2, x + w, y + h / 2);
    int start = (m.scopePos - 600) & 1023;
    for (int i = 0; i < 300; i++) {
        int a = (start + i) & 1023, b = (start + i + 1) & 1023;
        if (m.scope[a] <= 0.f && m.scope[b] > 0.f) { start = b; break; }
    }
    g.color(s.trace);
    int py = -1;
    for (int i = 0; i < w; i++) {
        float v = m.scope[(start + i * 300 / w) & 1023];
        int yy = y + h / 2 - (int)(dsp::clampf(v * 1.5f, -1.f, 1.f) * (h / 2 - 4));
        if (py >= 0) g.line(x + i - 1, py, x + i, yy);
        py = yy;
    }
    g.text(x + 8, y + 8, "OUTPUT (PRE FX)", 1.5f, s.legendDim);
}

void Ui::drawTube(int x, int y, int w, int h) {
    const Skin& s = S();
    const Patch& p = P(PRE_ON);
    bool on = p.p[PRE_ON] > 0.5f;
    float heat = on ? 0.45f + 0.55f * p.p[PRE_DRIVE] : 0.08f;
    heat *= 0.9f + 0.1f * std::sin(time * 13.f) * std::sin(time * 7.3f);
    int cx = x + w / 2;
    // glow behind the glass
    g.blitCentered(glowTex, cx, y + h / 2, w * 2, h, SDL_Color{255, 120, 30, 255}, (Uint8)(heat * 170), true);
    // glass envelope
    g.color(SDL_Color{160, 170, 190, 255}, 60);
    g.roundRect(cx - w / 2 + 10, y, w - 20, h - 20, 18);
    g.color(SDL_Color{230, 235, 255, 255}, 70);
    g.line(cx - w / 2 + 16, y + 20, cx - w / 2 + 16, y + h - 40);
    // plates and filament
    g.color(SDL_Color{60, 60, 64, 255});
    g.fill(cx - 22, y + 30, 12, h - 80); g.fill(cx + 10, y + 30, 12, h - 80);
    g.color(mix(SDL_Color{80, 20, 0, 255}, SDL_Color{255, 190, 80, 255}, heat));
    g.lineThick((float)cx, (float)(y + 36), (float)cx, (float)(y + h - 56), 3.f);
    // base and pins
    g.color(SDL_Color{20, 20, 22, 255}); g.fill(cx - w / 2 + 6, y + h - 22, w - 12, 18);
    g.color(SDL_Color{150, 150, 155, 255});
    for (int i = 0; i < 5; i++) g.fill(cx - 24 + i * 12, y + h - 4, 3, 6);
    g.text(cx, y + h + 8, on ? "12AX7 HOT" : "12AX7 COLD", 1.25f, on ? s.amber : s.legendDim, AL_CENTER);
}

void Ui::drawBattery(int x, int y, int w, int h) {
    const Skin& s = S();
    float charge = 1.f - P(FLG_STARVE).p[FLG_STARVE];
    g.color(s.legend, 200); g.rect(x, y, w, h); g.fill(x + w, y + h / 3, 5, h / 3);
    SDL_Color c = charge > 0.5f ? s.led : (charge > 0.25f ? s.amber : SDL_Color{255, 40, 30, 255});
    g.color(c);
    g.fill(x + 3, y + 3, (int)((w - 6) * charge), h - 6);
    char b[16]; std::snprintf(b, sizeof b, "%.1fV", 9.f - 4.9f * (1.f - charge));
    g.text(x + w / 2, y + h + 6, b, 1.5f, c, AL_CENTER);
}

void Ui::drawPageDecor() {
    const Skin& s = S();
    const Monitor& m = synth->mon;
    switch (page) {
        case P_OSC: {
            for (int b = 0; b < 2; b++) {
                int top = 56 + b * 342;
                drawPanel(8, top, 1008, 338, b ? "BANK B" : "BANK A", b == 1);
                drawGlowText((kSlX0 + kSlX1) / 2, top + 14, b ? "WAVEFORM BANK B" : "WAVEFORM BANK A", 2.f, s.legend, AL_CENTER);
                drawBankScale(kSlX0, top + 44, kSlX1 - kSlX0, 300 - 44);
            }
            break;
        }
        case P_FILTER: {
            drawPanel(8, 56, 600, 382, "VCF");
            drawFilterGraph(620, 76, 388, 354);
            drawPanel(8, 446, 1008, 290, "ENV 1  AMPLIFIER");
            drawEnvGraph(600, 486, 396, 230, ENV1_A, m.env1);
            break;
        }
        case P_ENV: {
            drawPanel(8, 56, 504, 330, "ENV 2  FILTER/MOD");
            drawPanel(512, 56, 504, 330, "ENV 3  MOD", true);
            drawEnvGraph(26, 220, 468, 150, ENV2_A, m.env2);
            drawEnvGraph(530, 220, 468, 150, ENV3_A, m.env3);
            drawPanel(8, 394, 1008, 342, "SAMPLE + HOLD");
            drawShGraph(392, 430, 606, 290);
            break;
        }
        case P_LFO: {
            drawPanel(8, 56, 1008, 680, "LFO 1-8");
            for (int k = 0; k < kNumLfos; k++) {
                int y0 = 62 + k * 84;
                char n[8]; std::snprintf(n, sizeof n, "LFO %d", k + 1);
                g.text(24, y0 + 30, n, 2.f, s.legend);
                drawLed(110, y0 + 38, 8, s.led, 0.5f + 0.5f * m.lfoVal[k]);
                drawLfoGraph(722, y0 + 16, 282, 60, k, m.lfoVal[k]);
                if (k < kNumLfos - 1) { g.color(s.legendDim, 40); g.line(20, y0 + 84, 1000, y0 + 84); }
            }
            break;
        }
        case P_MATRIX: {
            drawPanel(8, 56, 504, 680, "MATRIX 1-8");
            drawPanel(512, 56, 504, 680, "MATRIX 9-16", true);
            for (int col = 0; col < 2; col++) {
                int x0 = 12 + col * 506;
                g.text(x0 + 44, 80, "SOURCE", 1.5f, s.legendDim);
                g.text(x0 + 204, 80, "DESTINATION", 1.5f, s.legendDim);
                g.text(x0 + 386, 80, "DEPTH", 1.5f, s.legendDim);
            }
            for (int s2 = 0; s2 < kNumModSlots; s2++) {
                int col = s2 / 8, row = s2 % 8;
                char n[8]; std::snprintf(n, sizeof n, "%d", s2 + 1);
                g.text(12 + col * 506 + 8, 100 + row * 79 + 14, n, 2.f, s.legendDim);
                const ModSlot& ms = T().mod[s2];
                bool fast = isFastSource(ms.src) && isFastDest(ms.dst) && ms.amount != 0.f;
                if (fast) g.text(12 + col * 506 + 204, 100 + row * 79 + 48, "AUDIO RATE", 1.25f, s.amber);
            }
            break;
        }
        case P_VOICES: {
            drawPanel(8, 56, 1008, 232, "STEREO FIELD");
            drawStereoField(24, 80, 860, 196);
            drawPanel(8, 292, 1008, 150, "VOICE PAN  (MAX 70% L/R)");
            drawPanel(8, 448, 640, 288, "VOICING / UNISON / MPE");
            drawPanel(656, 448, 360, 288, "", true);
            drawScope(672, 470, 328, 250);
            break;
        }
        case P_FX1: {
            drawPanel(8, 56, 1008, 108, "SIGNAL CHAIN  (Y: BYPASS)");
            g.text(20, 114, "VOICES", 1.5f, s.legend);
            for (int i = 0; i < kNumFx; i++) {
                int ax = 128 + i * 166 - 16;
                g.color(s.legend, 160);
                g.lineThick((float)ax, 121.f, (float)(ax + 12), 121.f, 2.f);
                g.line(ax + 8, 117, ax + 12, 121); g.line(ax + 8, 125, ax + 12, 121);
            }
            g.text(960, 114, "> OUT", 1.5f, s.legend);
            drawPanel(8, 170, 330, 566, "TUBE PREAMP");
            drawTube(110, 560, 120, 150);
            drawPanel(346, 170, 330, 566, "FL9 FLANGER", true);
            g.text(520, 616, "BATTERY", 1.5f, s.legend);
            drawBattery(520, 636, 110, 34);
            drawPanel(684, 170, 332, 566, "JUNO CHORUS");
            {
                const Patch& p = P(CHO_ON);
                float lfo = 0.5f + 0.5f * std::sin(time * 6.2832f * (p.p[CHO_MODE] > 1.5f ? 2.f : (p.p[CHO_MODE] > 0.5f ? 0.86f : 0.51f)));
                bool on = p.p[CHO_ON] > 0.5f;
                g.text(850, 600, "BBD SWEEP", 1.5f, s.legend, AL_CENTER);
                drawLed(800, 640, 10, s.amber, on ? lfo : 0.f);
                drawLed(900, 640, 10, s.amber, on ? 1.f - lfo : 0.f);
                g.text(800, 660, "L", 1.5f, s.legendDim, AL_CENTER);
                g.text(900, 660, "R", 1.5f, s.legendDim, AL_CENTER);
            }
            break;
        }
        case P_FX2: {
            drawPanel(8, 56, 1008, 300, "DELAY");
            drawPanel(8, 362, 1008, 374, "REVERB", true);
            break;
        }
        case P_PRESETS: {
            drawPanel(8, 56, 520, 680, "PRESETS");
            g.text(20, 78, "FACTORY", 1.5f, s.legendDim);
            g.text(276, 78, "USER", 1.5f, s.legendDim);
            drawPanel(536, 56, 480, 680, "CROSSFADE + SYSTEM", true);
            g.text(556, 704, midiStatus, 1.25f, s.legend);
            g.text(556, 718, "CC16/48 = CROSSFADER   FX ARE NOT CROSSFADED", 1.f, s.legendDim);
            break;
        }
    }
}

void Ui::drawHeader() {
    const Skin& s = S();
    g.color(s.panelLo, 200);
    g.fill(0, 0, kW, 52);
    g.color(s.panelHi, 60); g.line(0, 52, kW, 52);
    drawGlowText(12, 6, "DEK8", 3.5f, neon() ? s.accent : s.legend);
    g.text(14, 38, "ULTRASONIC DIVIDE-DOWN", 1.f, s.legendDim);
    for (int i = 0; i < NUM_PAGES; i++) {
        int x = 150 + i * 96;
        bool on = i == page;
        if (!neon()) {
            g.gradientV(x, 4, 92, 22, SDL_Color{40, 40, 44, 255}, SDL_Color{14, 14, 16, 255});
            drawLed(x + 8, 15, 4, s.led, on ? 1.f : 0.f);
            g.text(x + 50, 11, kPageNames[i], 1.25f, on ? s.legend : s.legendDim, AL_CENTER);
        } else {
            g.color(on ? s.accent : SDL_Color{20, 10, 40, 255}, on ? 230 : 200);
            g.fill(x, 4, 92, 22);
            g.color(s.accent, 160); g.rect(x, 4, 92, 22);
            g.text(x + 46, 11, kPageNames[i], 1.25f, on ? s.screen : s.legend, AL_CENTER);
        }
    }
    const Monitor& m = synth->mon;
    g.text(162, 35, "VOICES", 1.25f, s.legendDim);
    for (int i = 0; i < kNumVoices; i++)
        drawLed(214 + i * 11, 40, 6, s.led,m.voiceActive[i] ? 0.3f + 0.7f * m.voiceLevel[i] : 0.f);
    g.text(310, 35, "OUT", 1.25f, s.legendDim);
    g.color(s.ledOff); g.fill(340, 34, 90, 4); g.fill(340, 41, 90, 4);
    g.color(s.led); g.fill(340, 34, (int)(std::min(1.f, m.peakL) * 90), 4); g.fill(340, 41, (int)(std::min(1.f, m.peakR) * 90), 4);
    char buf[64];
    std::snprintf(buf, sizeof buf, "CPU %2.0f%%", cpu * 100.f);
    g.text(444, 35, buf, 1.25f, cpu > 0.8f ? s.amber : s.legendDim);
    g.text(520, 35, keysMode ? "KEYS" : (grabbed ? "EDIT*" : "EDIT"), 1.25f, keysMode ? s.focus : s.legend);
    g.text(570, 35, target ? "EDIT B" : "EDIT A", 1.25f, target ? s.amber : s.led);
    // mini crossfader
    int mx = 640, mw = 160;
    g.text(mx - 10, 35, "A", 1.25f, s.led);
    g.color(s.slot); g.fill(mx, 38, mw, 5);
    g.color(mix(s.led, s.amber, synth->morphSmoothed()));
    g.fill(mx, 39, (int)(synth->morphSmoothed() * mw), 3);
    g.color(s.legend); g.fill(mx + (int)(synth->morph * (mw - 6)), 33, 6, 14);
    g.text(mx + mw + 6, 35, "B", 1.25f, s.amber);
    std::string an = synth->patchA.name, bn = synth->patchB.name;
    g.text(1016, 35, an.substr(0, 9) + " / " + bn.substr(0, 9), 1.25f, s.legendDim, AL_RIGHT);
}

void Ui::drawFooter() {
    const Skin& s = S();
    g.color(s.panelLo, 220);
    g.fill(0, 740, kW, 28);
    g.color(s.panelHi, 60); g.line(0, 740, kW, 740);
    Ctrl* c = focused();
    if (c) {
        std::string t = labelText(*c) + ": " + valueText(*c);
        g.text(12, 746, t, 2.f, s.legend);
    }
    const char* hint = keysMode ? "DPAD+ABXY PLAY  L1/R1 OCT  L2 LATCH  R2 CHORD  SELECT EDIT"
                                : (grabbed ? "UP/DN COARSE  L/R FINE  B DONE  R-STICK SWEEP"
                                           : "A GRAB  Y RESET  X PLAY  L1/R1 PAGE  SELECT KEYS");
    g.text(kW - 10, 750, hint, 1.25f, s.legendDim, AL_RIGHT);
}

void Ui::drawKeysOverlay() {
    const Skin& s = S();
    int x = 232, y = 590, w = 560, h = 130;
    g.color(s.screen, 235); g.fill(x, y, w, h);
    g.color(s.focus); g.rect(x, y, w, h);
    char buf[96];
    std::snprintf(buf, sizeof buf, "KEYS  ROOT %s  OCT %d%s%s", kNoteNames[root], keysOct,
                  latch ? "  LATCH" : "", chordMode ? "  CHORD" : "");
    g.text(x + w / 2, y + 10, buf, 1.5f, s.focus, AL_CENTER);
    const char* labels[8] = {"<", "V", ">", "^", "Y", "B", "A", "X"};
    const Btn btns[8] = {B_LEFT, B_DOWN, B_RIGHT, B_UP, B_Y, B_B, B_A, B_X};
    for (int i = 0; i < 8; i++) {
        int bx = x + 24 + i * 66, by = y + 36;
        bool on = held[btns[i]];
        g.color(on ? s.led : s.slot); g.fill(bx, by, 56, 80);
        g.color(s.legendDim); g.rect(bx, by, 56, 80);
        g.text(bx + 28, by + 28, labels[i], 2.f, on ? s.screen : s.legend, AL_CENTER);
    }
}

void Ui::draw() {
    if (builtSkin != skin) buildSkin();
    drawBackground();
    drawPageDecor();
    int f = focus[page];
    for (int i = 0; i < (int)ctrls.size(); i++) if (i != f) drawCtrl(ctrls[i], false);
    if (f >= 0 && f < (int)ctrls.size()) drawCtrl(ctrls[f], true);
    drawHeader();
    drawFooter();
    if (keysMode) drawKeysOverlay();
    if (toastT > 0.f) {
        const Skin& s = S();
        int w = g.textWidth(toastMsg, 2.f) + 40;
        Uint8 a = (Uint8)(std::min(1.f, toastT * 2.f) * 235);
        g.color(s.focus, a); g.fill(kW / 2 - w / 2, 84, w, 36);
        g.text(kW / 2, 94, toastMsg, 2.f, s.screen, AL_CENTER, a);
    }
    if (overlayTex) g.blit(overlayTex, 0, 0, kW, kH);
}
