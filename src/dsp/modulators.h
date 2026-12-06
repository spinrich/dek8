// Envelope generator and LFO.
#pragma once
#include "util.h"

namespace dsp {

struct Adsr {
    enum Stage { IDLE, ATTACK, DECAY, SUSTAIN, RELEASE };
    Stage stage = IDLE;
    float value = 0.f;
    float aInc = 0.f, dCoef = 0.f, sus = 0.f, rCoef = 0.f;

    void set(float a, float d, float s, float r, float sr) {
        aInc = 1.f / std::max(1.f, a * sr);
        dCoef = std::exp(-4.6f / std::max(1.f, d * sr));    // ~99% of the way in 'd'
        rCoef = std::exp(-4.6f / std::max(1.f, r * sr));
        sus = s;
    }
    void gate(bool on) {
        if (on) stage = ATTACK;
        else if (stage != IDLE) stage = RELEASE;
    }
    void kill() { stage = IDLE; value = 0.f; }
    bool active() const { return stage != IDLE; }

    inline float tick() {
        switch (stage) {
            case IDLE: return 0.f;
            case ATTACK:
                value += aInc;
                if (value >= 1.f) { value = 1.f; stage = DECAY; }
                break;
            case DECAY:
                value = sus + (value - sus) * dCoef;
                if (value - sus < 1e-4f) stage = SUSTAIN;
                break;
            case SUSTAIN: value = sus; break;
            case RELEASE:
                value *= rCoef;
                if (value < 1e-5f) { value = 0.f; stage = IDLE; }
                break;
        }
        return value;
    }
    // advance n samples at once (control-rate envelopes)
    float tickN(int n) { float v = value; for (int i = 0; i < n; i++) v = tick(); return v; }
};

// LFO, usable from 0.01 Hz up into the audio range.
// Shapes (continuous SHAPE control): 0 triangle, 1 sine, 2 ramp, 3 saw, 4 pulse, 5 random.
// PW is the pulse width for the pulse and the skew of the triangle.
// SMOOTH morphs between neighbouring shapes; STEPPED snaps to the nearest one.
// When ticked every sample the ramp, saw and pulse edges are polyBLEP band-limited,
// so audio-rate LFOs used for FM stay clean.
struct Lfo {
    float phase = 0.f;
    float held = 0.f;     // random shape value
    Rng rng;

    void reset(float startPhase) { phase = startPhase; }

    static inline float shape(int w, float t, float pw, float held, float dt) {
        switch (w) {
            case 0: {   // triangle, PW skews it towards a ramp/saw
                float r = pw;
                return t < r ? (2.f * t / r - 1.f) : (1.f - 2.f * (t - r) / (1.f - r));
            }
            case 1: return fastSin2Pi(t);
            case 2: return 2.f * t - 1.f - polyBlep(t, dt);
            case 3: return 1.f - 2.f * t + polyBlep(t, dt);
            case 4: {
                float v = t < pw ? 1.f : -1.f;
                float t2 = t - pw; if (t2 < 0.f) t2 += 1.f;
                return v + polyBlep(t, dt) - polyBlep(t2, dt);
            }
            default: return held;
        }
    }

    // Advance by inc (cycles), return -1..1. blepDt > 0 enables band-limiting (per-sample use).
    inline float tick(float inc, float shapeV, bool stepped, float pw, float blepDt, bool* wrapped = nullptr) {
        phase += inc;
        bool w = false;
        if (phase >= 1.f) { phase -= std::floor(phase); held = rng.bi(); w = true; }
        if (wrapped) *wrapped = w;
        shapeV = clampf(shapeV, 0.f, 5.f);
        if (stepped) return shape((int)(shapeV + 0.5f), phase, pw, held, blepDt);
        int w0 = (int)shapeV;
        float f = shapeV - (float)w0;
        float v = shape(w0, phase, pw, held, blepDt);
        if (f > 0.001f && w0 < 5) v += (shape(w0 + 1, phase, pw, held, blepDt) - v) * f;
        return v;
    }
};

} // namespace dsp
