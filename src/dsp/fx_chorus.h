// Stereo chorus after the Roland Juno-60/106: one bucket-brigade delay per side swept
// by a triangle LFO, the right side swept in anti-phase, the wet signal band-limited
// like a BBD, with its characteristic hiss. Modes:
//   I    - slow, gentle sweep
//   II   - faster, the classic lush setting
//   I+II - both buttons: a fast, shallow vibrato-like shimmer
// MIX 50% matches the hardware's fixed dry/wet balance.
#pragma once
#include "util.h"

namespace dsp {

struct Chorus {
    float sr = 48000.f;
    DelayLine dl[2];
    OnePole pre[2], post1[2], post2[2], hissLp, hissHp;
    float ph = 0.f;
    Rng rng{0x10600u};

    int mode = 0;
    float hiss = 0.2f, mix = 0.5f;

    void init(float s) {
        sr = s;
        for (auto& d : dl) d.init((int)(0.02f * sr));
        clear();
    }
    void clear() { for (int c = 0; c < 2; c++) { dl[c].clear(); pre[c].reset(); post1[c].reset(); post2[c].reset(); } }

    void process(float* L, float* R, int n) {
        static const float rate[3] = {0.513f, 0.863f, 9.75f};
        static const float minMs[3] = {1.66f, 1.66f, 3.30f};
        static const float maxMs[3] = {5.35f, 5.35f, 3.70f};
        int m = mode < 0 ? 0 : (mode > 2 ? 2 : mode);
        float hz = rate[m], lo = minMs[m] * sr / 1000.f, span = (maxMs[m] - minMs[m]) * sr / 1000.f;
        for (int c = 0; c < 2; c++) { pre[c].setLP(9000.f, sr); post1[c].setLP(7500.f, sr); post2[c].setLP(9500.f, sr); }
        hissLp.setLP(8000.f, sr); hissHp.setLP(800.f, sr);
        float hissAmt = hiss * hiss * 0.006f;
        float dryG = std::min(1.f, 2.f * (1.f - mix)), wetG = std::min(1.f, 2.f * mix);
        const float dt = 1.f / sr;
        for (int i = 0; i < n; i++) {
            ph += hz * dt; if (ph >= 1.f) ph -= 1.f;
            float tri = ph < 0.5f ? ph * 4.f - 1.f : 3.f - ph * 4.f;
            float h = hissHp.hp(hissLp.lp(rng.bi())) * hissAmt;
            float in[2] = {L[i], R[i]};
            float mono = 0.5f * (in[0] + in[1]);
            for (int c = 0; c < 2; c++) {
                dl[c].push(pre[c].lp(mono));
                float mod = c ? -tri : tri;
                float w = dl[c].read(lo + span * (0.5f + 0.5f * mod));
                w = post2[c].lp(post1[c].lp(w)) + h;
                (c ? R : L)[i] = in[c] * dryG + w * wetG;
            }
        }
    }
};

} // namespace dsp
