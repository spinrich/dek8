// The four voice filters. All run 2x oversampled and take a per-sample cutoff (Hz), so
// cutoff can be modulated at audio rate by LFOs, the oscillators or noise.
//
//  Filter440   - after the MOTM-440 (Synthesis Technology): a discrete-OTA four-stage
//                lowpass with resonance compensation and 2/3/4-pole taps, here one
//                continuous POLES control so the slope can be morphed.
//  Filter480   - after the MOTM-480: a 2-pole (12 dB/oct) state-variable lowpass /
//                highpass with a soft-saturating resonant path.
//  FilterDelta - after the Megaohm Delta: an aggressive 2-pole lowpass / bandpass whose
//                integrators are current-limited, so resonance growls and clips.
//  FilterQ150  - after the Synthesizers.com Q150: a 4-pole transistor-ladder lowpass,
//                saturating per stage, with the classic loss of bass as resonance rises.
//
// These are character models written from the published topologies and the way the
// modules behave; they are not circuit-level simulations.
#pragma once
#include "util.h"

namespace dsp {

inline float onePoleCoef(float fc, float srO) {
    fc = clampf(fc, 10.f, srO * 0.24f);
    return 1.f - fastExp2(-kTwoPi * fc / srO * 1.4426950f);
}

struct Filter440 {
    float s[4] = {0, 0, 0, 0};
    float prevIn = 0.f;
    void reset() { s[0] = s[1] = s[2] = s[3] = 0.f; prevIn = 0.f; }

    void process(float* buf, int n, float sr, const float* fc, float res, float drive, float poles) {
        const float srO = sr * 2.f;
        float k = res * 4.3f;
        float comp = 1.f + res * 0.9f;
        float inGain = drive * 0.85f;
        float p = clampf(poles, 2.f, 4.f);
        float w2 = 0.f, w3 = 0.f, w4 = 0.f;
        if (p < 3.f) { w3 = p - 2.f; w2 = 1.f - w3; }
        else { w4 = p - 3.f; w3 = 1.f - w4; }
        float outGain = 1.f / (0.6f + 0.4f * clampf(drive, 0.5f, 2.f));
        for (int i = 0; i < n; i++) {
            float g = onePoleCoef(fc[i], srO);
            float x = buf[i] * inGain;
            float acc = 0.f;
            for (int o = 0; o < 2; o++) {
                float xi = o == 0 ? 0.5f * (x + prevIn) : x;
                float u = fastTanh(xi * comp - k * s[3]);
                s[0] += g * (u - fastTanh(s[0]));
                s[1] += g * (fastTanh(s[0]) - fastTanh(s[1]));
                s[2] += g * (fastTanh(s[1]) - s[2]);
                s[3] += g * (s[2] - s[3]);
                acc += w2 * s[1] + w3 * s[2] + w4 * s[3];
            }
            prevIn = x;
            buf[i] = acc * 0.5f * outGain;
        }
        for (float& v : s) v = denormKill(v);
    }
};

struct Filter480 {
    float s1 = 0.f, s2 = 0.f, prevIn = 0.f;
    void reset() { s1 = s2 = prevIn = 0.f; }

    void process(float* buf, int n, float sr, const float* fc, float res, float drive, bool highpass) {
        const float srO = sr * 2.f;
        const float R = 0.707f * (1.f - clampf(res, 0.f, 1.02f)) + 0.004f;   // damping
        const float inGain = drive * 0.8f;
        const float outGain = (1.f / (0.65f + 0.35f * clampf(drive, 0.5f, 2.f))) * (1.f - 0.35f * res);
        for (int i = 0; i < n; i++) {
            float g = fastTan(kPi * clampf(fc[i], 10.f, srO * 0.2f) / srO);
            float den = 1.f / (1.f + 2.f * R * g + g * g);
            float x = buf[i] * inGain;
            float acc = 0.f;
            for (int o = 0; o < 2; o++) {
                float xi = o == 0 ? 0.5f * (x + prevIn) : x;
                float hp = (xi - (2.f * R + g) * s1 - s2) * den;
                float bp = g * hp + s1;
                s1 = g * hp + bp;
                float lp = g * bp + s2;
                s2 = g * bp + lp;
                s1 = 2.f * fastTanh(s1 * 0.5f);      // OTA-style saturation in the resonant loop
                acc += highpass ? hp : lp;
            }
            prevIn = x;
            buf[i] = acc * 0.5f * outGain;
        }
        s1 = denormKill(s1); s2 = denormKill(s2);
    }
};

struct FilterDelta {
    float lp = 0.f, bp = 0.f, prevIn = 0.f;
    void reset() { lp = bp = prevIn = 0.f; }

    void process(float* buf, int n, float sr, const float* fc, float res, float drive, bool bandpass) {
        const float srO = sr * 2.f;
        const float q = 2.f * (1.f - clampf(res, 0.f, 1.f)) + 0.02f;
        const float inGain = drive * 1.1f;
        const float outGain = bandpass ? 0.9f : 0.75f;
        for (int i = 0; i < n; i++) {
            float f = 2.f * fastSin2Pi(0.5f * clampf(fc[i], 10.f, srO * 0.15f) / srO);
            float x = buf[i] * inGain;
            float acc = 0.f;
            for (int o = 0; o < 2; o++) {
                float xi = o == 0 ? 0.5f * (x + prevIn) : x;
                float hp = xi - q * bp - lp;
                bp += f * fastTanh(hp * 1.4f);       // current-limited integrators
                lp += f * fastTanh(bp * 1.4f);
                bp = clampf(bp, -3.f, 3.f);
                lp = clampf(lp, -3.f, 3.f);
                acc += bandpass ? bp : lp;
            }
            prevIn = x;
            buf[i] = acc * 0.5f * outGain;
        }
        lp = denormKill(lp); bp = denormKill(bp);
    }
};

struct FilterQ150 {
    float s[4] = {0, 0, 0, 0};
    float t[4] = {0, 0, 0, 0};   // tanh of each stage, carried between samples
    float prevIn = 0.f;
    void reset() { for (int i = 0; i < 4; i++) s[i] = t[i] = 0.f; prevIn = 0.f; }

    void process(float* buf, int n, float sr, const float* fc, float res, float drive) {
        const float srO = sr * 2.f;
        const float k = res * 4.1f;
        const float inGain = drive * 1.2f;
        const float outGain = (1.f + res * 0.6f) / (0.7f + 0.3f * clampf(drive, 0.5f, 2.f));
        for (int i = 0; i < n; i++) {
            float g = onePoleCoef(fc[i], srO);
            float x = buf[i] * inGain;
            float acc = 0.f;
            for (int o = 0; o < 2; o++) {
                float xi = o == 0 ? 0.5f * (x + prevIn) : x;
                float u = fastTanh(xi - k * s[3]);
                s[0] += g * (u - t[0]);    t[0] = fastTanh(s[0]);
                s[1] += g * (t[0] - t[1]); t[1] = fastTanh(s[1]);
                s[2] += g * (t[1] - t[2]); t[2] = fastTanh(s[2]);
                s[3] += g * (t[2] - t[3]); t[3] = fastTanh(s[3]);
                acc += s[3];
            }
            prevIn = x;
            buf[i] = acc * 0.5f * outGain;
        }
        for (float& v : s) v = denormKill(v);
    }
};

} // namespace dsp
