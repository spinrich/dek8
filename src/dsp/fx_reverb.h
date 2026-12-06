// Reverb inspired by the character of vintage algorithmic reverbs (in the spirit of
// Valhalla VintageVerb): several reverb "modes" with different tank geometry and
// modulation, and a COLOR switch that limits the tank bandwidth and adds modulation
// grit like 1970s / 1980s hardware, or runs clean and wide ("NOW").
//
// Structure: predelay -> input filters -> early diffusion (allpasses) -> attack
// smear -> 8-line feedback delay network (Hadamard mix) with modulated lines,
// in-loop late diffusion, bass multiplier crossover and high-cut damping.
#pragma once
#include "util.h"

namespace dsp {

struct Reverb {
    static constexpr int N = 8;
    float sr = 48000.f;
    DelayLine pre;
    Allpass early[2][4];
    Allpass attackAp[2][2];
    DelayLine line[N];
    ModAllpass lateAp[N];
    OnePole bassXover[N], damp[N];
    OnePole inLo[2], inHi[2];
    float lfoPh[N];
    float rndCur[N], rndTgt[N];
    float curLen[N];
    float fb[N];
    Rng rng{0xBEEF1234u};

    // live params (normalised, set per block)
    int mode = 0, color = 2;
    float mix = 0, predelay = 0, decay = 0.5f, size = 0.6f, attack = 0.3f, ediff = 0.7f,
          ldiff = 0.6f, modRate = 0.3f, modDepth = 0.4f, hicut = 0.75f, locut = 0.05f, bass = 0.5f;

    struct ModeDef { float lens[N]; float modScale; bool randomMod; float ldiffScale; float hicutScale; float sizeScale; };

    static const ModeDef& modeDef(int m) {
        static const ModeDef defs[7] = {
            {{37.1f, 41.3f, 47.9f, 53.3f, 59.9f, 67.7f, 73.1f, 79.3f}, 1.0f, true, 1.0f, 1.0f, 1.0f},   // concert
            {{37.1f, 41.3f, 47.9f, 53.3f, 59.9f, 67.7f, 73.1f, 79.3f}, 0.8f, false, 1.0f, 1.8f, 1.1f},  // bright hall
            {{14.3f, 17.9f, 21.1f, 23.9f, 27.7f, 31.3f, 34.9f, 38.3f}, 0.5f, false, 1.25f, 1.3f, 1.0f}, // plate
            {{9.1f, 11.3f, 13.7f, 15.1f, 17.9f, 19.7f, 22.3f, 25.1f}, 0.3f, true, 0.8f, 1.0f, 1.0f},    // room
            {{19.3f, 23.9f, 29.1f, 31.7f, 37.3f, 41.9f, 45.7f, 50.3f}, 0.6f, true, 0.9f, 0.9f, 1.0f},   // chamber
            {{37.1f, 41.3f, 47.9f, 53.3f, 59.9f, 67.7f, 73.1f, 79.3f}, 2.5f, true, 1.0f, 1.0f, 1.3f},   // random space
            {{37.1f, 41.3f, 47.9f, 53.3f, 59.9f, 67.7f, 73.1f, 79.3f}, 6.0f, true, 1.1f, 1.0f, 1.5f},   // chaotic hall
        };
        return defs[m < 0 ? 0 : (m > 6 ? 6 : m)];
    }

    void init(float sampleRate) {
        sr = sampleRate;
        pre.init((int)(0.3f * sr));
        static const float eMs[4] = {4.7f, 3.6f, 12.7f, 9.3f};
        for (int c = 0; c < 2; c++) {
            for (int i = 0; i < 4; i++) {
                early[c][i].init((int)(0.03f * sr));
                early[c][i].setLen((uint32_t)(eMs[i] * (c ? 1.07f : 1.f) * sr / 1000.f));
            }
            for (int i = 0; i < 2; i++) attackAp[c][i].init((int)(0.08f * sr));
        }
        for (int i = 0; i < N; i++) {
            line[i].init((int)(0.26f * sr));
            lateAp[i].init((int)(0.03f * sr));
            lfoPh[i] = (float)i / N;
            rndCur[i] = rndTgt[i] = 0.f;
            curLen[i] = 0.f;
            fb[i] = 0.f;
        }
    }

    void clear() {
        pre.clear();
        for (int i = 0; i < N; i++) { line[i].clear(); lateAp[i].d.clear(); fb[i] = 0.f; }
        for (auto& c : early) for (auto& a : c) a.d.clear();
        for (auto& c : attackAp) for (auto& a : c) a.d.clear();
    }

    void process(float* L, float* R, int n) {
        if (mix < 0.0005f) return;
        const ModeDef& md = modeDef(mode);
        float colorCeil = color == 0 ? 6500.f : (color == 1 ? 11000.f : 20000.f);
        float colorMod = color == 0 ? 1.8f : (color == 1 ? 1.3f : 1.f);
        float hiHz = std::min(colorCeil, 20.f * std::pow(1000.f, hicut) * md.hicutScale);
        float loHz = 20.f * std::pow(1000.f, locut);
        float rt60 = 0.2f * std::pow(100.f, decay);
        float bm = 0.25f * std::pow(16.f, bass);
        float sizeF = (0.35f + 1.25f * size) * md.sizeScale;
        float modHz = 0.05f * std::pow(100.f, modRate) * (mode == 6 ? 2.f : 1.f);
        float modSamps = modDepth * md.modScale * colorMod * sr / 1000.f;   // up to ~ms
        float eg = ediff * 0.72f;
        float ag = attack * 0.65f;
        float lg = ldiff * 0.55f * md.ldiffScale;
        if (lg > 0.75f) lg = 0.75f;
        float preSamps = 1.f + predelay * 0.25f * sr;
        uint32_t att0 = (uint32_t)((8.f + 40.f * attack) * sr / 1000.f);
        uint32_t att1 = (uint32_t)((13.f + 55.f * attack) * sr / 1000.f);
        for (int c = 0; c < 2; c++) {
            attackAp[c][0].setLen(att0 + c * 37);
            attackAp[c][1].setLen(att1 + c * 53);
            inLo[c].setLP(loHz, sr);
            inHi[c].setLP(hiHz, sr);
        }
        float tgtLen[N], gLow[N], gHigh[N], apLen[N];
        for (int i = 0; i < N; i++) {
            tgtLen[i] = md.lens[i] * sizeF * sr / 1000.f;
            if (curLen[i] <= 0.f) curLen[i] = tgtLen[i];
            apLen[i] = (3.1f + 0.73f * i) * sizeF * sr / 1000.f;
            float total = tgtLen[i] + apLen[i];
            gHigh[i] = std::pow(10.f, -3.f * total / (rt60 * sr));
            gLow[i] = std::pow(10.f, -3.f * total / (rt60 * bm * sr));
            if (gLow[i] > 0.9995f) gLow[i] = 0.9995f;
            bassXover[i].setLP(250.f, sr);
            damp[i].setLP(hiHz, sr);
        }
        const float lenSlew = 0.0005f;
        float dryG = std::min(1.f, 2.f * (1.f - mix));
        float wetG = std::min(1.f, 2.f * mix) * 0.6f;
        const float dt = 1.f / sr;

        for (int s = 0; s < n; s++) {
            float inL = L[s], inR = R[s];
            pre.push(0.5f * (inL + inR));
            float pd = pre.read(preSamps);
            // keep stereo image going into the tank by blending a little side signal
            float side = 0.25f * (inL - inR);
            float x[2] = {pd + side, pd - side};
            for (int c = 0; c < 2; c++) {
                float v = inHi[c].lp(x[c]);
                v = inLo[c].hp(v);
                for (int i = 0; i < 4; i++) v = early[c][i].process(v, eg);
                if (ag > 0.02f) { v = attackAp[c][0].process(v, ag); v = attackAp[c][1].process(v, ag); }
                x[c] = v;
            }
            // read tank lines
            float o[N];
            for (int i = 0; i < N; i++) {
                curLen[i] += (tgtLen[i] - curLen[i]) * lenSlew;
                float m;
                if (md.randomMod) {
                    lfoPh[i] += modHz * dt * (0.7f + 0.09f * i);
                    if (lfoPh[i] >= 1.f) { lfoPh[i] -= 1.f; rndCur[i] = rndTgt[i]; rndTgt[i] = rng.bi(); }
                    float t = lfoPh[i] * lfoPh[i] * (3.f - 2.f * lfoPh[i]);
                    m = rndCur[i] + (rndTgt[i] - rndCur[i]) * t;
                } else {
                    lfoPh[i] += modHz * dt * (0.9f + 0.05f * i);
                    if (lfoPh[i] >= 1.f) lfoPh[i] -= 1.f;
                    m = std::sin(lfoPh[i] * kTwoPi);
                }
                float d = curLen[i] + modSamps * (1.f + m) + 2.f;
                o[i] = line[i].read(d);
            }
            // Hadamard mix (8-point fast butterfly)
            float h[N];
            for (int i = 0; i < N; i++) h[i] = o[i];
            for (int len = 1; len < N; len <<= 1)
                for (int i = 0; i < N; i += len << 1)
                    for (int j = i; j < i + len; j++) {
                        float a = h[j], b = h[j + len];
                        h[j] = a + b; h[j + len] = a - b;
                    }
            const float norm = 0.35355339f;
            for (int i = 0; i < N; i++) {
                float v = h[i] * norm;
                v = lateAp[i].process(v, lg, apLen[i]);
                float lo = bassXover[i].lp(v);
                float hi = v - lo;
                v = lo * gLow[i] + hi * gHigh[i];
                v = damp[i].lp(v);
                float inj = (i & 1) ? x[1] : x[0];
                if (i & 2) inj = -inj;
                line[i].push(denormKill(v + inj * 0.5f));
            }
            float wl = o[0] - o[2] + o[4] - o[6] + 0.5f * (o[1] - o[5]);
            float wr = o[1] - o[3] + o[5] - o[7] + 0.5f * (o[2] - o[6]);
            L[s] = inL * dryG + wl * wetG;
            R[s] = inR * dryG + wr * wetG;
        }
    }
};

} // namespace dsp
