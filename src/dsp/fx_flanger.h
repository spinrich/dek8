// Stereo flanger after the Ibanez FL9 pedal: a bucket-brigade delay swept by a
// triangle LFO, with the pedal's four controls (SPEED, WIDTH, REGEN, D-TIME), made
// stereo by running the right channel's sweep at an adjustable phase offset.
//
// STARVE simulates the pedal's 9 V battery dying. As the supply drops:
//  - headroom shrinks and the bias shifts, so the BBD and its buffers clip early and
//    lopsidedly (the "splatty" fuzz of a flat battery),
//  - the LFO slows and wavers, and the BBD clock gets unstable,
//  - bandwidth falls and clock/compander noise rises,
//  - the signal sputters: quiet passages gate out and tails cut off in bursts,
//  - overall level sags.
#pragma once
#include "util.h"

namespace dsp {

struct Flanger {
    float sr = 48000.f;
    DelayLine dl[2];
    OnePole bw1[2], bw2[2], hpIn[2], noiseLp;
    float ph = 0.f, fb[2] = {0, 0};
    float env = 0.f, gate = 1.f, sputter = 1.f, sputterTgt = 1.f;
    float wobble = 0.f, wobbleTgt = 0.f, jitter = 0.f;
    Rng rng{0xF19F19u};

    float speed = 0.3f, width = 0.6f, regen = 0.5f, dtime = 0.3f, starve = 0.f, stereo = 0.5f, mix = 0.5f;

    void init(float s) {
        sr = s;
        for (auto& d : dl) d.init((int)(0.04f * sr));
        clear();
    }
    void clear() {
        for (int c = 0; c < 2; c++) { dl[c].clear(); fb[c] = 0.f; bw1[c].reset(); bw2[c].reset(); hpIn[c].reset(); }
        env = 0.f; gate = 1.f;
    }

    static inline float tri(float p) { return p < 0.5f ? p * 4.f - 1.f : 3.f - p * 4.f; }

    // asymmetric clipper; threshold falls and bias rises as the battery dies
    static inline float starveClip(float x, float thr, float bias) {
        return (fastTanh((x + bias) / thr) - fastTanh(bias / thr)) * thr;
    }

    void process(float* L, float* R, int n) {
        const float s = starve;
        const float volt = 1.f - 0.55f * s;                         // 9 V -> ~4 V
        const float hz = flangerHzF(speed) * (1.f - 0.5f * s);
        const float baseMs = 0.25f * std::pow(32.f, dtime);
        const float msS = sr / 1000.f;
        const float thr = 1.6f * volt * volt + 0.05f;
        const float bias = 0.35f * s * s;
        const float bwHz = 9000.f * (1.f - 0.65f * s);
        const float fbAmt = regen * 0.92f;
        const float hiss = 0.0008f + 0.01f * s * s;
        const float gateThr = 0.12f * s * s;
        const float dryG = std::min(1.f, 2.f * (1.f - mix)), wetG = std::min(1.f, 2.f * mix);
        const float outLvl = 1.f - 0.35f * s;
        const float rOff = stereo * 0.5f;
        const float envA = 1.f - std::exp(-1.f / (0.002f * sr)), envR = 1.f - std::exp(-1.f / (0.06f * sr));
        const float gateS = 1.f - std::exp(-1.f / (0.004f * sr));
        for (int c = 0; c < 2; c++) {
            bw1[c].setLP(bwHz, sr); bw2[c].setLP(bwHz * 1.2f, sr);
            hpIn[c].setLP(25.f, sr);
        }
        noiseLp.setLP(4000.f, sr);
        const float dt = 1.f / sr;
        for (int i = 0; i < n; i++) {
            // LFO with battery wobble
            wobble += (wobbleTgt - wobble) * 0.0004f;
            if (rng.uni() < 0.0003f) wobbleTgt = rng.bi();
            ph += hz * (1.f + 0.25f * s * wobble) * dt;
            if (ph >= 1.f) ph -= 1.f;
            jitter += (rng.bi() - jitter) * 0.02f;
            float in[2] = {L[i], R[i]};
            float lvl = 0.5f * (std::fabs(in[0]) + std::fabs(in[1]));
            env += (lvl > env ? envA : envR) * (lvl - env);
            // gating and random sputter when starved
            float gTgt = (s > 0.01f && env < gateThr) ? 0.f : 1.f;
            if (s > 0.55f) {
                if (rng.uni() < 0.0006f * s) sputterTgt = rng.uni() < 0.5f ? 0.15f : 1.f;
                sputter += (sputterTgt - sputter) * 0.01f;
            } else sputter = sputterTgt = 1.f;
            gate += (gTgt - gate) * gateS;
            float noise = noiseLp.lp(rng.bi()) * hiss;
            for (int c = 0; c < 2; c++) {
                float p0 = ph + (c ? rOff : 0.f);
                if (p0 >= 1.f) p0 -= 1.f;
                float sweep = 0.5f + 0.5f * tri(p0);
                float dMs = baseMs * (1.f + 3.f * width * sweep) * (1.f + 0.08f * s * jitter);
                float x = hpIn[c].hp(in[c]);
                float v = starveClip(x + fb[c] * fbAmt, thr, bias);
                dl[c].push(v);
                float w = dl[c].read(std::max(1.f, dMs * msS));
                w = bw2[c].lp(bw1[c].lp(w)) + noise;
                fb[c] = denormKill(w);
                float y = in[c] * dryG + w * wetG;
                y = starveClip(y, thr * 1.3f, bias * 0.5f);
                (c ? R : L)[i] = y * outLvl * gate * sputter;
            }
        }
    }

    static float flangerHzF(float v) { return 0.05f * std::pow(200.f, v); }
};

} // namespace dsp
