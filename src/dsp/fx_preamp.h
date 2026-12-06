// Tube preamp: a modelled valve drive stage.
//  AMOUNT    - input gain into the tubes (clean warmth -> heavy overdrive)
//  CHARACTER - 0 = a single warm triode: biased off-centre so it clips softly and
//              asymmetrically (mostly even harmonics) with a gentle low-end bloom.
//              1 = a hot cascaded stage: brighter pre-emphasis, a second gain stage,
//              tighter bass and more supply sag, so it compresses and snarls.
//  TONE      - post-drive tilt (dark <-> bright)
//  OUTPUT    - level after the stage (auto-compensated so AMOUNT doesn't jump in volume)
// The shaper runs 2x oversampled. Grid-current "sag" follows the signal envelope and
// pulls the bias, which gives the touch-sensitive bloom of a real tube stage.
#pragma once
#include "util.h"

namespace dsp {

struct Preamp {
    float sr = 48000.f;
    float drive = 0.3f, character = 0.3f, tone = 0.5f, level = 0.5f;
    OnePole hpIn[2], preEmph[2], aaLp[2], toneLp[2], dcOut[2];
    float prevX[2] = {0, 0}, env[2] = {0, 0};

    void init(float s) { sr = s; clear(); }
    void clear() {
        for (int c = 0; c < 2; c++) {
            hpIn[c].reset(); preEmph[c].reset(); aaLp[c].reset(); toneLp[c].reset(); dcOut[c].reset();
            prevX[c] = env[c] = 0.f;
        }
    }

    // triode-ish asymmetric transfer: soft on the positive side, harder grid clipping negative
    static inline float triode(float x, float bias) {
        float y = x + bias;
        float pos = fastTanh(y);
        float neg = y / (1.f + std::fabs(y) * 1.6f);
        return (y >= 0.f ? pos : neg) - fastTanh(bias);
    }

    void process(float* L, float* R, int n) {
        float* ch[2] = {L, R};
        float gain = 1.f + drive * drive * 40.f;
        float bias = 0.12f + 0.25f * (1.f - character);
        float emph = character * 0.8f;          // high-frequency pre-emphasis amount
        float stage2 = clampf(character * 2.f - 1.f, 0.f, 1.f);
        float lowCut = 30.f + 170.f * character;
        float comp = 1.f / (0.6f + 0.4f * std::sqrt(gain));
        float outLvl = 2.f * level * comp * (1.f + 0.6f * drive);
        float sagAmt = 0.15f + 0.45f * character;
        float envA = 1.f - std::exp(-1.f / (0.004f * sr)), envR = 1.f - std::exp(-1.f / (0.12f * sr));
        const float toneHz = 1800.f;
        for (int c = 0; c < 2; c++) {
            hpIn[c].setLP(lowCut, sr);
            preEmph[c].setLP(1200.f, sr);
            aaLp[c].setLP(sr * 0.42f, sr * 2.f);
            toneLp[c].setLP(toneHz, sr);
            dcOut[c].setLP(8.f, sr);
        }
        for (int c = 0; c < 2; c++) {
            float* b = ch[c];
            for (int i = 0; i < n; i++) {
                float x = hpIn[c].hp(b[i]);
                float lo = preEmph[c].lp(x);
                x = x + emph * (x - lo);                  // brighten before the tube
                float a = std::fabs(x * gain);
                env[c] += (a > env[c] ? envA : envR) * (a - env[c]);
                float sag = 1.f / (1.f + sagAmt * env[c] * 0.25f);
                float bs = bias * sag;
                float acc = 0.f;
                for (int o = 0; o < 2; o++) {          // 2x oversampled shaper
                    float xi = (o == 0 ? 0.5f * (x + prevX[c]) : x) * gain * sag;
                    float y = triode(xi, bs);
                    if (stage2 > 0.f) y += stage2 * (triode(y * 3.f, bs * 0.5f) * 0.6f - y);
                    acc += aaLp[c].lp(y);
                }
                prevX[c] = x;
                float y = 0.5f * acc;
                float t = toneLp[c].lp(y);
                y = t + (y - t) * (tone * 2.f);           // tilt: 0.5 = flat
                b[i] = dcOut[c].hp(y) * outLvl;
            }
        }
    }
};

} // namespace dsp
