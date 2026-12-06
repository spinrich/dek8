#include "gfx.h"
#include "font.h"
#include <cmath>
#include <cctype>
#include <vector>
#include <algorithm>

static SDL_Texture* textureFrom(SDL_Renderer* r, std::vector<Uint32>& px, int w, int h, bool smooth) {
    SDL_Surface* s = SDL_CreateRGBSurfaceFrom(px.data(), w, h, 32, w * 4,
                                              0x00FF0000, 0x0000FF00, 0x000000FF, 0xFF000000);
    if (!s) return nullptr;
    SDL_SetHint(SDL_HINT_RENDER_SCALE_QUALITY, smooth ? "1" : "0");
    SDL_Texture* t = SDL_CreateTextureFromSurface(r, s);
    SDL_SetHint(SDL_HINT_RENDER_SCALE_QUALITY, "0");
    SDL_FreeSurface(s);
    if (t) SDL_SetTextureBlendMode(t, SDL_BLENDMODE_BLEND);
    return t;
}

static bool glyphPixel(int g, int col, int row) {
    if (col < 0 || col >= 5 || row < 0 || row >= 7) return false;
    return kFont[g].rows[row][col] == '#';
}

// Font atlases: 128 cells in a 16x8 grid. The crisp one is the raw 5x7 bitmap; the
// smooth one (4x) draws each pixel as a round dot and joins neighbours with strokes,
// which reads like a printed panel legend when scaled.
bool Gfx::init(SDL_Renderer* renderer) {
    r = renderer;
    SDL_SetRenderDrawBlendMode(r, SDL_BLENDMODE_BLEND);
    {
        const int W = 16 * 6, H = 8 * 8;
        std::vector<Uint32> px(W * H, 0);
        for (int g = 0; g < kFontCount; g++) {
            int code = (unsigned char)kFont[g].c;
            int cx = (code % 16) * 6, cy = (code / 16) * 8;
            for (int row = 0; row < 7; row++)
                for (int col = 0; col < 5; col++)
                    if (glyphPixel(g, col, row)) px[(cy + row) * W + cx + col] = 0xFFFFFFFFu;
        }
        font = textureFrom(r, px, W, H, false);
    }
    {
        const int S = 4, CW = 6 * S, CH = 8 * S, W = 16 * CW, H = 8 * CH;
        std::vector<float> cov(W * H, 0.f);
        const float rad = 1.45f;   // stroke radius in 4x pixels
        for (int g = 0; g < kFontCount; g++) {
            int code = (unsigned char)kFont[g].c;
            int ox = (code % 16) * CW, oy = (code / 16) * CH;
            // segments between lit pixels (including diagonals where no orthogonal path exists)
            std::vector<float> seg;
            for (int row = 0; row < 7; row++)
                for (int col = 0; col < 5; col++) {
                    if (!glyphPixel(g, col, row)) continue;
                    float x0 = col + 0.5f, y0 = row + 0.5f;
                    seg.insert(seg.end(), {x0, y0, x0, y0});
                    if (glyphPixel(g, col + 1, row)) seg.insert(seg.end(), {x0, y0, x0 + 1, y0});
                    if (glyphPixel(g, col, row + 1)) seg.insert(seg.end(), {x0, y0, x0, y0 + 1});
                    if (glyphPixel(g, col + 1, row + 1) && !glyphPixel(g, col + 1, row) && !glyphPixel(g, col, row + 1))
                        seg.insert(seg.end(), {x0, y0, x0 + 1, y0 + 1});
                    if (glyphPixel(g, col - 1, row + 1) && !glyphPixel(g, col - 1, row) && !glyphPixel(g, col, row + 1))
                        seg.insert(seg.end(), {x0, y0, x0 - 1, y0 + 1});
                }
            for (int py = 0; py < CH; py++)
                for (int pxx = 0; pxx < CW; pxx++) {
                    float x = (pxx + 0.5f) / S, y = (py + 0.5f) / S;
                    float best = 1e9f;
                    for (size_t k = 0; k < seg.size(); k += 4) {
                        float ax = seg[k], ay = seg[k + 1], bx = seg[k + 2], by = seg[k + 3];
                        float dx = bx - ax, dy = by - ay;
                        float l2 = dx * dx + dy * dy;
                        float t = l2 > 0.f ? std::max(0.f, std::min(1.f, ((x - ax) * dx + (y - ay) * dy) / l2)) : 0.f;
                        float ex = x - (ax + t * dx), ey = y - (ay + t * dy);
                        best = std::min(best, ex * ex + ey * ey);
                    }
                    float d = std::sqrt(best) * S;   // in 4x pixels
                    float c = std::max(0.f, std::min(1.f, rad + 0.5f - d));
                    cov[(oy + py) * W + ox + pxx] = c;
                }
        }
        std::vector<Uint32> px(W * H);
        for (int i = 0; i < W * H; i++) px[i] = ((Uint32)(cov[i] * 255.f + 0.5f) << 24) | 0x00FFFFFFu;
        fontSmooth = textureFrom(r, px, W, H, true);
    }
    return font && fontSmooth;
}

void Gfx::shutdown() {
    if (font) SDL_DestroyTexture(font);
    if (fontSmooth) SDL_DestroyTexture(fontSmooth);
    font = fontSmooth = nullptr;
}

void Gfx::text(int x, int y, const std::string& s, float scale, SDL_Color c, Align al, Uint8 alpha) {
    int w = textWidth(s, scale);
    if (al == AL_CENTER) x -= w / 2;
    else if (al == AL_RIGHT) x -= w;
    bool crisp = scale < 1.25f;
    SDL_Texture* t = crisp ? font : fontSmooth;
    int cw = crisp ? 6 : 24, ch = crisp ? 8 : 32;
    SDL_SetTextureColorMod(t, c.r, c.g, c.b);
    SDL_SetTextureAlphaMod(t, alpha);
    float fx = (float)x;
    for (char chr : s) {
        int code = std::toupper((unsigned char)chr);
        if (code < 0 || code > 127) code = '?';
        if (code != ' ') {
            SDL_Rect src{(code % 16) * cw, (code / 16) * ch, cw, ch};
            SDL_Rect dst{(int)std::lround(fx), y, (int)std::lround(6 * scale), (int)std::lround(8 * scale)};
            SDL_RenderCopy(r, t, &src, &dst);
        }
        fx += 6 * scale;
    }
}

SDL_Texture* Gfx::sprite(int w, int h, int ss, const std::function<Px(float, float)>& f) {
    std::vector<Uint32> px(w * h);
    float inv = 1.f / (ss * ss);
    for (int y = 0; y < h; y++)
        for (int x = 0; x < w; x++) {
            float ar = 0, ag = 0, ab = 0, aa = 0;
            for (int sy = 0; sy < ss; sy++)
                for (int sx = 0; sx < ss; sx++) {
                    Px p = f(x + (sx + 0.5f) / ss, y + (sy + 0.5f) / ss);
                    ar += p.r * p.a; ag += p.g * p.a; ab += p.b * p.a; aa += p.a;
                }
            float a = aa * inv;
            Uint32 R = 0, G = 0, B = 0;
            if (aa > 0.f) {
                R = (Uint32)std::min(255.f, ar / aa * 255.f + 0.5f);
                G = (Uint32)std::min(255.f, ag / aa * 255.f + 0.5f);
                B = (Uint32)std::min(255.f, ab / aa * 255.f + 0.5f);
            }
            Uint32 A = (Uint32)std::min(255.f, a * 255.f + 0.5f);
            px[y * w + x] = A << 24 | R << 16 | G << 8 | B;
        }
    return textureFrom(r, px, w, h, true);
}

void Gfx::blit(SDL_Texture* t, int x, int y, int w, int h, SDL_Color mod, Uint8 alpha, bool additive) {
    if (!t) return;
    SDL_SetTextureColorMod(t, mod.r, mod.g, mod.b);
    SDL_SetTextureAlphaMod(t, alpha);
    SDL_SetTextureBlendMode(t, additive ? SDL_BLENDMODE_ADD : SDL_BLENDMODE_BLEND);
    SDL_Rect dst{x, y, w, h};
    SDL_RenderCopy(r, t, nullptr, &dst);
}

void Gfx::gradientV(int x, int y, int w, int h, SDL_Color top, SDL_Color bot, Uint8 a) {
    for (int i = 0; i < h; i++) {
        color(mix(top, bot, h > 1 ? (float)i / (h - 1) : 0.f), a);
        line(x, y + i, x + w - 1, y + i);
    }
}

void Gfx::lineThick(float x0, float y0, float x1, float y1, float t) {
    if (t <= 1.5f) { line((int)x0, (int)y0, (int)x1, (int)y1); return; }
    float dx = x1 - x0, dy = y1 - y0;
    float len = std::sqrt(dx * dx + dy * dy);
    if (len < 0.01f) return;
    float nx = -dy / len, ny = dx / len;
    int steps = (int)std::ceil(t);
    for (int i = 0; i < steps; i++) {
        float o = (float)i - (t - 1.f) * 0.5f;
        line((int)std::lround(x0 + nx * o), (int)std::lround(y0 + ny * o),
             (int)std::lround(x1 + nx * o), (int)std::lround(y1 + ny * o));
    }
}

void Gfx::circleFill(int cx, int cy, int rad) {
    for (int dy = -rad; dy <= rad; dy++) {
        int dx = (int)std::sqrt((float)(rad * rad - dy * dy));
        line(cx - dx, cy + dy, cx + dx, cy + dy);
    }
}

void Gfx::circle(int cx, int cy, int rad) { arc(cx, cy, rad, 0.f, 6.2831853f, 1); }

void Gfx::arc(int cx, int cy, int rad, float a0, float a1, int t) {
    if (a1 < a0) std::swap(a0, a1);
    int segs = std::max(8, (int)((a1 - a0) * rad / 3.f));
    for (int k = 0; k < t; k++) {
        float rr = (float)rad - k;
        float px = cx + std::cos(a0) * rr, py = cy + std::sin(a0) * rr;
        for (int i = 1; i <= segs; i++) {
            float a = a0 + (a1 - a0) * i / segs;
            float nx = cx + std::cos(a) * rr, ny = cy + std::sin(a) * rr;
            line((int)std::lround(px), (int)std::lround(py), (int)std::lround(nx), (int)std::lround(ny));
            px = nx; py = ny;
        }
    }
}

void Gfx::roundRect(int x, int y, int w, int h, int rad) {
    if (rad <= 0) { fill(x, y, w, h); return; }
    fill(x + rad, y, w - 2 * rad, h);
    fill(x, y + rad, rad, h - 2 * rad);
    fill(x + w - rad, y + rad, rad, h - 2 * rad);
    for (int dy = 0; dy < rad; dy++) {
        int dx = (int)std::sqrt((float)(rad * rad - (rad - dy) * (rad - dy)));
        line(x + rad - dx, y + dy, x + rad - 1, y + dy);
        line(x + w - rad, y + dy, x + w - rad + dx - 1, y + dy);
        line(x + rad - dx, y + h - 1 - dy, x + rad - 1, y + h - 1 - dy);
        line(x + w - rad, y + h - 1 - dy, x + w - rad + dx - 1, y + h - 1 - dy);
    }
}

SDL_Color mix(SDL_Color a, SDL_Color b, float t) {
    auto m = [t](Uint8 x, Uint8 y) { return (Uint8)std::lround(x + (y - x) * t); };
    return SDL_Color{m(a.r, b.r), m(a.g, b.g), m(a.b, b.b), 255};
}

SDL_Color scaleColor(SDL_Color a, float k) {
    auto s = [k](Uint8 x) { float v = x * k; return (Uint8)(v > 255.f ? 255 : (v < 0 ? 0 : v)); };
    return SDL_Color{s(a.r), s(a.g), s(a.b), 255};
}
