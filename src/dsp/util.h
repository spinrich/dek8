// Small DSP helpers shared by every module.
#pragma once
#include <cmath>
#include <cstdint>
#include <cstring>
#include <algorithm>
#include <vector>

namespace dsp {

constexpr float kPi = 3.14159265358979f;
constexpr float kTwoPi = 6.28318530717958f;

inline float clampf(float x, float lo, float hi) { return x < lo ? lo : (x > hi ? hi : x); }
inline float lerpf(float a, float b, float t) { return a + (b - a) * t; }

// Rational tanh approximation, accurate enough for saturation, cheap on ARM.
inline float fastTanh(float x) {
    x = clampf(x, -4.5f, 4.5f);
    float x2 = x * x;
    return x * (27.f + x2) / (27.f + 9.f * x2);
}

// 2^x (x clamped to +-60). Polynomial for the fraction, exponent built from bits: cheap
// enough to call every sample for audio-rate pitch and cutoff modulation.
inline float fastExp2(float x) {
    x = x < -60.f ? -60.f : (x > 60.f ? 60.f : x);
    float ip = std::floor(x);
    float f = x - ip;
    float p = 1.f + f * (0.6931472f + f * (0.2402265f + f * (0.0555041f + f * 0.0096181f)));
    int32_t bits = ((int32_t)ip + 127) << 23;
    float s;
    std::memcpy(&s, &bits, 4);
    return p * s;
}

inline float semisToRatio(float s) { return fastExp2(s * (1.f / 12.f)); }
inline float mtof(float note) { return 440.f * fastExp2((note - 69.f) * (1.f / 12.f)); }

// tan(x) for 0 <= x < ~1.3 (Pade 3/2); used for filter coefficients every sample.
inline float fastTan(float x) {
    float x2 = x * x;
    return x * (15.f - x2) / (15.f - 6.f * x2);
}

// sin(2*pi*ph) for ph in [0,1), max error about 0.001.
inline float fastSin2Pi(float ph) {
    float x = ph < 0.5f ? ph : ph - 1.f;   // -0.5..0.5
    float y = 8.f * x - 16.f * x * std::fabs(x);
    return 0.225f * (y * std::fabs(y) - y) + y;
}

// Two-sample polyBLEP residual; t = phase 0..1, dt = phase increment per sample.
inline float polyBlep(float t, float dt) {
    if (dt <= 0.f) return 0.f;
    if (t < dt) { t /= dt; return t + t - t * t - 1.f; }
    if (t > 1.f - dt) { t = (t - 1.f) / dt; return t * t + t + t + 1.f; }
    return 0.f;
}

// Fast xorshift RNG; one per voice / module so nothing shares state across threads.
struct Rng {
    uint32_t s = 0x12345678u;
    explicit Rng(uint32_t seed = 0x12345678u) : s(seed ? seed : 1u) {}
    uint32_t next() { s ^= s << 13; s ^= s >> 17; s ^= s << 5; return s; }
    float uni() { return (next() >> 8) * (1.f / 16777216.f); }       // 0..1
    float bi() { return uni() * 2.f - 1.f; }                         // -1..1
};

// One-pole low/high pass with cached coefficient.
struct OnePole {
    float a = 0.f, z = 0.f;
    void setLP(float fc, float sr) { a = 1.f - std::exp(-kTwoPi * clampf(fc, 1.f, sr * 0.49f) / sr); }
    float lp(float x) { z += a * (x - z); return z; }
    float hp(float x) { z += a * (x - z); return x - z; }
    void reset() { z = 0.f; }
};

// Fractional delay line with linear interpolation (power-of-two buffer).
struct DelayLine {
    std::vector<float> buf;
    uint32_t mask = 0, w = 0;
    void init(int maxSamples) {
        uint32_t n = 1;
        while (n < (uint32_t)maxSamples + 4) n <<= 1;
        buf.assign(n, 0.f);
        mask = n - 1;
        w = 0;
    }
    void clear() { std::fill(buf.begin(), buf.end(), 0.f); }
    void push(float x) { buf[w] = x; w = (w + 1) & mask; }
    // delay in samples, >= 1
    // readInt(1) is the most recently pushed sample.
    float read(float d) const {
        if (d < 1.f) d = 1.f;
        float maxD = (float)(mask - 2);
        if (d > maxD) d = maxD;
        uint32_t i = (uint32_t)d;
        float f = d - (float)i;
        float s0 = buf[(w - i) & mask];
        float s1 = buf[(w - i - 1) & mask];
        return s0 + (s1 - s0) * f;
    }
    float readInt(uint32_t d) const { return buf[(w - d) & mask]; }
    uint32_t size() const { return mask + 1; }
};

// Schroeder allpass with its own (integer) delay.
struct Allpass {
    DelayLine d;
    uint32_t len = 1;
    void init(int maxLen) { d.init(maxLen); }
    void setLen(uint32_t l) { len = std::max<uint32_t>(1, std::min<uint32_t>(l, d.size() - 2)); }
    float process(float x, float g) {
        float delayed = d.readInt(len);
        float v = x + g * delayed;
        d.push(v);
        return delayed - g * v;
    }
};

// Modulated allpass (fractional delay), used inside the reverb tank.
struct ModAllpass {
    DelayLine d;
    void init(int maxLen) { d.init(maxLen); }
    float process(float x, float g, float delay) {
        float delayed = d.read(delay);
        float v = x + g * delayed;
        d.push(v);
        return delayed - g * v;
    }
};

inline float denormKill(float x) { return (std::fabs(x) < 1e-15f) ? 0.f : x; }

} // namespace dsp
