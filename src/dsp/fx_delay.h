// Stereo delay in the spirit of Valhalla Delay's vintage modes:
//  TAPE    - wow + flutter on the read head, saturation that grows with AGE,
//            head-bump-ish low end and darkening repeats; time changes glide (pitch).
//  BBD     - bucket-brigade: bandwidth falls as delay time grows, light clock
//            modulation, soft clipping; AGE adds hiss-free murk.
//  DIGITAL - clean repeats, filters only.
// PING-PONG crossfeeds the feedback between channels; DIFFUSION smears repeats
// through allpasses inside the loop.
#pragma once
#include "util.h"

namespace dsp {

struct Delay {
    float sr = 48000.f;
    DelayLine dl[2];
    OnePole lo[2], hi[2], bbdLp[2], bbdLp2[2];
    Allpass diff[2][2];
    float curTime[2] = {0, 0};
    float fbSig[2] = {0, 0};
    float wowPh = 0.f, flutPh = 0.f, drift = 0.f, driftTgt = 0.f;
    Rng rng{0xD31A7u};

    int mode = 0;
    float timeL = 0.5f, timeR = 0.55f, fdbk = 0.35f, wow = 0.2f, age = 0.3f,
          locut = 0.1f, hicut = 0.8f, ping = 0.5f, diffusion = 0.f, mix = 0.f;

    void init(float sampleRate) {
        sr = sampleRate;
        for (int c = 0; c < 2; c++) {
            dl[c].init((int)(2.2f * sr));
            diff[c][0].init(4096); diff[c][0].setLen((uint32_t)(0.0071f * sr) + c * 13);
            diff[c][1].init(4096); diff[c][1].setLen((uint32_t)(0.0113f * sr) + c * 17);
        }
    }
    void clear() {
        for (int c = 0; c < 2; c++) { dl[c].clear(); fbSig[c] = 0; diff[c][0].d.clear(); diff[c][1].d.clear(); }
    }

    void process(float* L, float* R, int n) {
        if (mix < 0.0005f) { fbSig[0] = fbSig[1] = 0.f; return; }
        float tgt[2] = {delayMsF(timeL) * sr / 1000.f, delayMsF(timeR) * sr / 1000.f};
        for (int c = 0; c < 2; c++) if (curTime[c] <= 0.f) curTime[c] = tgt[c];
        float hiHz = 20.f * std::pow(1000.f, hicut);
        float loHz = 20.f * std::pow(1000.f, locut);
        float drive = 1.f, satMix = 0.f, wowDepth = 0.f, flutDepth = 0.f;
        if (mode == 0) {          // tape
            hiHz = std::min(hiHz, 16000.f - 11000.f * age);
            drive = 1.f + 3.f * age;
            satMix = 1.f;
            wowDepth = wow * 0.004f * sr;       // up to ~4 ms of wow
            flutDepth = wow * 0.00035f * sr;
        } else if (mode == 1) {   // BBD: bandwidth tied to delay length
            float avgMs = 0.5f * (tgt[0] + tgt[1]) * 1000.f / sr;
            float bw = 9000.f * std::sqrt(80.f / std::max(avgMs, 20.f));
            bw *= (1.f - 0.6f * age);
            hiHz = std::min(hiHz, std::max(800.f, bw));
            drive = 1.f + 1.5f * age;
            satMix = 0.7f;
            wowDepth = wow * 0.0012f * sr;
            flutDepth = 0.f;
        }
        for (int c = 0; c < 2; c++) {
            lo[c].setLP(loHz, sr);
            hi[c].setLP(hiHz, sr);
            bbdLp[c].setLP(hiHz, sr);
            bbdLp2[c].setLP(hiHz * 1.3f, sr);
        }
        float dg = diffusion * 0.6f;
        float dryG = std::min(1.f, 2.f * (1.f - mix));
        float wetG = std::min(1.f, 2.f * mix);
        float straight = 1.f - ping, cross = ping;
        const float slew = mode == 2 ? 0.0015f : 0.00025f;   // tape glides slower
        const float dt = 1.f / sr;

        for (int s = 0; s < n; s++) {
            wowPh += 0.55f * dt; if (wowPh >= 1.f) wowPh -= 1.f;
            flutPh += 6.3f * dt; if (flutPh >= 1.f) flutPh -= 1.f;
            drift += (driftTgt - drift) * 0.0005f;
            if (rng.uni() < 0.0002f) driftTgt = rng.bi();
            float mod = wowDepth * (0.5f + 0.5f * std::sin(wowPh * kTwoPi) + 0.3f * drift) +
                        flutDepth * (0.5f + 0.5f * std::sin(flutPh * kTwoPi));
            float in[2] = {L[s], R[s]};
            // in full ping-pong, feed a mono sum into the left line only
            float monoIn = 0.5f * (in[0] + in[1]);
            float feedIn[2] = {in[0] * straight + monoIn * cross, in[1] * straight};
            float wet[2];
            for (int c = 0; c < 2; c++) {
                curTime[c] += (tgt[c] - curTime[c]) * slew;
                float d = curTime[c] + mod * (c ? 0.93f : 1.f) + 1.f;
                wet[c] = dl[c].read(d);
            }
            float fbL = wet[0] * straight + wet[1] * cross;
            float fbR = wet[1] * straight + wet[0] * cross;
            float fbv[2] = {fbL, fbR};
            for (int c = 0; c < 2; c++) {
                float v = fbv[c] * fdbk;
                v = hi[c].lp(v);
                if (mode == 1) v = bbdLp2[c].lp(bbdLp[c].lp(v));
                v = lo[c].hp(v);
                if (dg > 0.01f) { v = diff[c][0].process(v, dg); v = diff[c][1].process(v, dg); }
                if (satMix > 0.f) v = v + satMix * (fastTanh(v * drive) / drive - v);
                else v = clampf(v, -2.f, 2.f);
                dl[c].push(denormKill(feedIn[c] + v));
            }
            L[s] = in[0] * dryG + wet[0] * wetG;
            R[s] = in[1] * dryG + wet[1] * wetG;
        }
    }

    static float delayMsF(float v) { return 10.f * std::pow(200.f, v); }
};

} // namespace dsp
