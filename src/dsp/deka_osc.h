// Double-Deka-style stepped oscillator.
//
// The hardware runs an ultrasonic core and divides it down: a counter walks through
// ten steps per cycle and each step outputs the voltage of one slider, so the
// waveform is a staircase drawn by the sliders. Two banks (A and B) share the core,
// each with its own octave divider, so they stay phase-locked.
//
// Here the step count is variable (2..32), each step can glide into the next
// ("smooth"), bank B can be detuned/phase-shifted, bank B can frequency-modulate the
// shared core, and either bank can frequency-modulate itself through the mod matrix
// (oscillators are modulation sources). Hard steps are band-limited with polyBLEP
// corrections, one per step boundary crossed, so many boundaries per sample are
// handled. The banks are rendered to separate buffers so the A/B mix can be modulated
// at audio rate after the oscillator.
#pragma once
#include "util.h"
#include "../params.h"

namespace dsp {

struct DekaBankSettings {
    int steps = 10;
    float smooth = 0.f;      // 0 = hard staircase, 1 = linear ramp between steps
    float octMul = 1.f;      // 2^octave (fractional while morphing / modulated)
    const float* values = nullptr;   // step values, -1..1
};

struct DekaOsc {
    double u[2] = {0.0, 0.0};        // per-bank phase (0..1)
    float pending[2] = {0, 0};        // output delayed by one sample for polyBLEP
    float pendingCorr[2] = {0, 0};    // correction already accumulated for 'pending'
    float last[2] = {0, 0};           // last naive bank values (FM feedback)
    float bOff = 0.f;                 // current phase offset of bank B

    void reset(float bPhase) {
        u[0] = 0.0;
        u[1] = bPhase;
        bOff = bPhase;
        pending[0] = pending[1] = pendingCorr[0] = pendingCorr[1] = 0.f;
        last[0] = last[1] = 0.f;
    }

    void setBPhase(float off) {
        if (off == bOff) return;
        u[1] += (double)(off - bOff);
        u[1] -= std::floor(u[1]);
        bOff = off;
    }

    static inline float stepValue(const DekaBankSettings& b, double ph) {
        double x = ph * b.steps;
        int i = (int)x;
        if (i >= b.steps) i = b.steps - 1;
        float v = b.values[i];
        if (b.smooth > 0.f) {
            float q = (float)(x - i);
            float start = 1.f - b.smooth;
            if (q > start) {
                float nxt = b.values[(i + 1) % b.steps];
                v += (nxt - v) * ((q - start) / b.smooth);
            }
        }
        return v;
    }

    inline float advanceBank(int k, const DekaBankSettings& b, double inc, float& corrNow, float& corrPrev) {
        double prev = u[k];
        double now = prev + inc;
        double n = (double)b.steps;
        bool hard = b.smooth <= 0.f || (b.smooth / (n * inc)) < 1.0;
        if (hard) {
            long long iPrev = (long long)std::floor(prev * n);
            long long iNow = (long long)std::floor(now * n);
            long long crossings = iNow - iPrev;
            if (crossings > 0 && crossings <= 12) {
                for (long long bIdx = iPrev + 1; bIdx <= iNow; bIdx++) {
                    int after = (int)(bIdx % b.steps);
                    int before = (after + b.steps - 1) % b.steps;
                    float delta = b.values[after] - b.values[before];
                    if (delta == 0.f) continue;
                    float d = (float)((now - (double)bIdx / n) / inc);   // samples since boundary
                    d = clampf(d, 0.f, 1.f);
                    corrNow += -0.5f * delta * (1.f - d) * (1.f - d);
                    corrPrev += 0.5f * delta * d * d;
                }
            }
        }
        now -= std::floor(now);
        u[k] = now;
        if (hard) {
            int i = (int)(now * n);
            if (i >= b.steps) i = b.steps - 1;
            return b.values[i];
        }
        return stepValue(b, now);
    }

    // Render n samples into outA / outB (overwritten). freq = per-sample base frequency.
    // detuneRatio applies to bank B only. xmod = B -> core FM (the hardware-style cross
    // modulation); fmA / fmB = matrix routings OSC A/B -> PITCH (2 octaves per unit).
    void render(float* outA, float* outB, int n, float sr, const float* freq,
                const DekaBankSettings& A, const DekaBankSettings& B,
                float detuneRatio, float xmod, float fmA, float fmB) {
        const float invSr = 1.f / sr;
        const bool fm = xmod > 0.f || fmA != 0.f || fmB != 0.f;
        for (int s = 0; s < n; s++) {
            float fc = freq[s];
            if (fm) fc *= fastExp2(xmod * 3.f * last[1] + 2.f * (fmA * last[0] + fmB * last[1]));
            double baseInc = (double)(fc * invSr);
            if (baseInc > 0.45) baseInc = 0.45;
            float cN[2] = {0, 0}, cP[2] = {0, 0};
            float a = advanceBank(0, A, std::min(0.45, baseInc * A.octMul), cN[0], cP[0]);
            float b = advanceBank(1, B, std::min(0.45, baseInc * B.octMul * detuneRatio), cN[1], cP[1]);
            last[0] = a; last[1] = b;
            outA[s] = pending[0] + pendingCorr[0] + cP[0];
            outB[s] = pending[1] + pendingCorr[1] + cP[1];
            pending[0] = a; pendingCorr[0] = cN[0];
            pending[1] = b; pendingCorr[1] = cN[1];
        }
    }
};

} // namespace dsp
