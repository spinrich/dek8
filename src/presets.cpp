#include "presets.h"
#include <cmath>
#include <cstdio>
#include <cstring>
#include <cstdlib>
#include <cctype>
#include <filesystem>
#include <algorithm>

namespace fs = std::filesystem;

const char* const kShapeNames[SH_COUNT] = {"SAW", "RAMP", "TRIANGLE", "SINE", "SQUARE", "PULSE", "RANDOM", "FLAT"};

void applyShape(Patch& p, int bank, int shape, unsigned seed) {
    int N = (int)p.p[bank ? OSC_B_STEPS : OSC_A_STEPS];
    if (N < 2) N = 2;
    unsigned s = seed * 2654435761u + 12345u;
    for (int i = 0; i < kMaxSteps; i++) {
        float t = (float)(i % N) / (float)N;
        float v = 0.5f;
        switch (shape) {
            case SH_SAW: v = 1.f - (float)(i % N) / (N - 1); break;
            case SH_RAMP: v = (float)(i % N) / (N - 1); break;
            case SH_TRI: v = t < 0.5f ? t * 2.f : 2.f - t * 2.f; break;
            case SH_SINE: v = 0.5f + 0.5f * std::sin(t * 6.2831853f); break;
            case SH_SQUARE: v = t < 0.5f ? 1.f : 0.f; break;
            case SH_PULSE: v = t < 0.2f ? 1.f : 0.f; break;
            case SH_RANDOM: s = s * 1103515245u + 12345u; v = (float)((s >> 8) & 0xFFFF) / 65535.f; break;
            case SH_FLAT: v = 0.5f; break;
        }
        p.sliders[bank][i] = v;
    }
}

// ---------------- factory presets ----------------

static void name(Patch& p, const char* n) { std::snprintf(p.name, sizeof p.name, "%s", n); }
static void setMod(Patch& p, int slot, int src, int dst, float amt) { p.mod[slot] = {(uint8_t)src, (uint8_t)dst, amt}; }
static void lfo(Patch& p, int k, float rate, float shape, int mode = 0, float pw = 0.5f, bool stepped = false) {
    int b = LFO1_RATE + (k - 1) * kLfoStride;
    p.p[b] = rate; p.p[b + 1] = shape; p.p[b + 2] = pw; p.p[b + 3] = stepped ? 1.f : 0.f; p.p[b + 4] = (float)mode;
}
static void fxOrder(Patch& p, int a, int b, int c, int d, int e) {
    p.p[FX_ORDER1] = (float)a; p.p[FX_ORDER2] = (float)b; p.p[FX_ORDER3] = (float)c;
    p.p[FX_ORDER4] = (float)d; p.p[FX_ORDER5] = (float)e;
}
static void formant(Patch& p, int bank, float f1, float f2) {
    int N = (int)p.p[bank ? OSC_B_STEPS : OSC_A_STEPS];
    for (int i = 0; i < kMaxSteps; i++) {
        float t = (float)(i % N) / N * 6.2831853f;
        float v = 0.55f * std::sin(t) + 0.3f * std::sin(t * f1) + 0.2f * std::sin(t * f2);
        p.sliders[bank][i] = 0.5f + 0.45f * v;
    }
}

static std::vector<Patch> factory() {
    std::vector<Patch> out;
    Patch p;

    // 1. The module's own sound: ten sliders drawn as a saw, banks an octave apart.
    p.init(); name(p, "DEKA SAW");
    p.p[FLT_TYPE] = FT_440; p.p[FLT_CUTOFF] = 0.6f; p.p[FLT_RES] = 0.25f; p.p[FLT_ENV] = 0.35f;
    p.p[REV_MIX] = 0.18f;
    out.push_back(p);

    // 2. Random sliders at high divisions, plate reverb.
    p.init(); name(p, "ULTRASONIC BELLS");
    p.p[OSC_A_STEPS] = 7; p.p[OSC_B_STEPS] = 5; p.p[OSC_A_OCT] = 2; p.p[OSC_B_OCT] = 1;
    applyShape(p, 0, SH_RANDOM, 7); applyShape(p, 1, SH_RANDOM, 11);
    p.p[OSC_B_DETUNE] = 7; p.p[ENV1_A] = 0.f; p.p[ENV1_D] = 0.62f; p.p[ENV1_S] = 0.f; p.p[ENV1_R] = 0.6f;
    p.p[FLT_TYPE] = FT_480; p.p[FLT_CUTOFF] = 0.85f; p.p[FLT_ENV] = 0.1f;
    p.p[REV_MODE] = 2; p.p[REV_MIX] = 0.4f; p.p[REV_DECAY] = 0.7f;
    setMod(p, 5, S_LFO1, D_A_ROTATE, 0.15f); lfo(p, 1, 0.3f, 1);
    setMod(p, 6, S_PRESSURE, D_B_DEPTH, 0.5f);
    out.push_back(p);

    // 3. Sine-drawn sliders with smoothing, Juno chorus II.
    p.init(); name(p, "GLASS STAIRS");
    p.p[OSC_A_STEPS] = 16; applyShape(p, 0, SH_SINE); p.p[OSC_A_GLIDE] = 0.3f;
    p.p[OSC_B_STEPS] = 4; p.p[OSC_B_OCT] = 1; applyShape(p, 1, SH_SQUARE); p.p[OSC_MIX] = 0.3f;
    p.p[FLT_CUTOFF] = 0.78f; p.p[ENV1_A] = 0.2f; p.p[ENV1_R] = 0.55f;
    p.p[CHO_ON] = 1; p.p[CHO_MODE] = 1; p.p[REV_MIX] = 0.3f;
    setMod(p, 5, S_PRESSURE, D_MIX, 0.6f);
    out.push_back(p);

    // 4. Two LFOs walking tilt and rotation, chorus into delay into reverb.
    p.init(); name(p, "NEON RAIN");
    p.p[OSC_A_STEPS] = 12; p.p[OSC_B_STEPS] = 12; p.p[OSC_B_OCT] = 0; p.p[OSC_B_DETUNE] = 9;
    applyShape(p, 0, SH_TRI); applyShape(p, 1, SH_SAW);
    p.p[ENV1_A] = 0.55f; p.p[ENV1_S] = 0.85f; p.p[ENV1_R] = 0.65f; p.p[FLT_CUTOFF] = 0.55f; p.p[FLT_ENV] = 0.15f;
    setMod(p, 5, S_LFO1, D_A_TILT, 0.3f); setMod(p, 6, S_LFO2, D_B_ROTATE, 0.5f);
    lfo(p, 1, 0.35f, 1); lfo(p, 2, 0.2f, 5, 1);
    p.p[CHO_ON] = 1; p.p[CHO_MODE] = 0; p.p[DLY_ON] = 1; p.p[DLY_MIX] = 0.2f;
    p.p[REV_MIX] = 0.45f; p.p[REV_DECAY] = 0.68f;
    out.push_back(p);

    // 5. Formant-drawn bank, unison pairs spread wide, chorus I+II, random space reverb.
    p.init(); name(p, "TOKYO NIGHT PAD");
    p.p[OSC_A_STEPS] = 20; p.p[OSC_B_STEPS] = 9; p.p[OSC_B_OCT] = 1; p.p[OSC_A_GLIDE] = 0.5f;
    formant(p, 0, 3.f, 7.f); applyShape(p, 1, SH_TRI);
    p.p[UNISON] = 2; p.p[UNI_DETUNE] = 0.35f; p.p[UNI_SPREAD] = 1.f;
    p.p[ENV1_A] = 0.62f; p.p[ENV1_R] = 0.72f; p.p[FLT_CUTOFF] = 0.5f; p.p[FLT_RES] = 0.35f;
    lfo(p, 1, 0.25f, 1, 2);
    setMod(p, 5, S_LFO1, D_CUTOFF, 0.15f); setMod(p, 6, S_RANDOM, D_PAN, 0.4f); setMod(p, 7, S_LFO2, D_B_SLIDER0 + 4, 0.4f);
    p.p[REV_MODE] = 5; p.p[REV_MIX] = 0.5f; p.p[REV_DECAY] = 0.75f; p.p[REV_COLOR] = 1;
    p.p[CHO_ON] = 1; p.p[CHO_MODE] = 2; p.p[CHO_MIX] = 0.4f; p.p[DLY_ON] = 1; p.p[DLY_MIX] = 0.18f; p.p[DLY_MODE] = 1;
    out.push_back(p);

    // 6. Legato bass through the ladder and the tube preamp.
    p.init(); name(p, "BITSTEP BASS");
    p.p[VOICE_MODE] = 2; p.p[GLIDE] = 0.3f;
    p.p[OSC_A_STEPS] = 4; p.p[OSC_A_OCT] = -1; applyShape(p, 0, SH_SQUARE);
    p.p[OSC_B_STEPS] = 3; p.p[OSC_B_OCT] = -2; applyShape(p, 1, SH_SAW);
    p.p[FLT_TYPE] = FT_Q150; p.p[FLT_CUTOFF] = 0.32f; p.p[FLT_RES] = 0.55f; p.p[FLT_DRIVE] = 1.5f; p.p[FLT_ENV] = 0.5f;
    p.p[ENV2_D] = 0.35f; p.p[ENV2_S] = 0.1f;
    p.p[PRE_ON] = 1; p.p[PRE_DRIVE] = 0.45f; p.p[PRE_CHAR] = 0.6f; p.p[REV_ON] = 0;
    out.push_back(p);

    // 7. Every LFO drives one slider: the waveform keeps redrawing itself.
    p.init(); name(p, "WALKING SLIDERS");
    p.p[OSC_A_STEPS] = 10; applyShape(p, 0, SH_SAW);
    lfo(p, 1, 0.45f, 4, 1, 0.3f); lfo(p, 2, 0.38f, 1, 1); lfo(p, 3, 0.31f, 0, 1); lfo(p, 4, 0.27f, 2, 1);
    setMod(p, 5, S_LFO1, D_A_SLIDER0 + 2, 0.5f); setMod(p, 6, S_LFO2, D_A_SLIDER0 + 6, 0.6f);
    setMod(p, 7, S_LFO3, D_A_SLIDER0 + 4, -0.5f); setMod(p, 8, S_LFO4, D_B_SLIDER0 + 1, -0.6f);
    p.p[FLT_CUTOFF] = 0.7f; p.p[REV_MIX] = 0.3f; p.p[DLY_ON] = 1; p.p[DLY_MIX] = 0.25f;
    out.push_back(p);

    // 8. Formant sliders through the Delta bandpass; slide rotates the vowel.
    p.init(); name(p, "FORMANT CHOIR");
    p.p[OSC_A_STEPS] = 24; p.p[OSC_B_STEPS] = 24; p.p[OSC_B_OCT] = 0; p.p[OSC_B_DETUNE] = -6;
    formant(p, 0, 5.f, 9.f); formant(p, 1, 4.f, 11.f); p.p[OSC_A_GLIDE] = 0.6f; p.p[OSC_B_GLIDE] = 0.6f;
    p.p[FLT_TYPE] = FT_DELTA; p.p[FLT_RESP] = 1; p.p[FLT_CUTOFF] = 0.6f; p.p[FLT_RES] = 0.35f; p.p[FLT_ENV] = 0.1f;
    p.p[ENV1_A] = 0.5f; p.p[ENV1_R] = 0.6f;
    setMod(p, 1, S_SLIDE, D_A_ROTATE, 0.5f);
    setMod(p, 5, S_LFO1, D_A_ROTATE, 0.25f); lfo(p, 1, 0.18f, 1, 1);
    p.p[CHO_ON] = 1; p.p[CHO_MODE] = 1; p.p[REV_MIX] = 0.45f; p.p[REV_DECAY] = 0.7f;
    out.push_back(p);

    // 9. S&H clocked at 1/8 notes jumps bank A between octaves.
    p.init(); name(p, "OCTAVE LADDER");
    p.p[OSC_A_STEPS] = 8; p.p[OSC_B_STEPS] = 8; p.p[OSC_B_OCT] = 1;
    applyShape(p, 0, SH_TRI); applyShape(p, 1, SH_SAW); p.p[OSC_XMOD] = 0.15f;
    p.p[SH_INPUT] = 8; p.p[SH_SYNC] = 2; p.p[SH_DIV] = 3;
    setMod(p, 5, S_SH, D_A_OCT, 0.34f);
    p.p[FLT_CUTOFF] = 0.62f; p.p[FLT_RES] = 0.3f; p.p[DLY_ON] = 1; p.p[DLY_MIX] = 0.22f; p.p[REV_MIX] = 0.2f;
    out.push_back(p);

    // 10. Plucks through the 480 lowpass into a ping-pong delay.
    p.init(); name(p, "PLUCKED GRID");
    p.p[OSC_A_STEPS] = 6; applyShape(p, 0, SH_PULSE); p.p[OSC_B_STEPS] = 10;
    p.p[ENV1_A] = 0.f; p.p[ENV1_D] = 0.5f; p.p[ENV1_S] = 0.f; p.p[ENV1_R] = 0.45f;
    p.p[FLT_TYPE] = FT_480; p.p[FLT_CUTOFF] = 0.3f; p.p[FLT_RES] = 0.4f; p.p[FLT_ENV] = 0.6f;
    p.p[ENV2_D] = 0.4f; p.p[ENV2_S] = 0.f;
    p.p[DLY_ON] = 1; p.p[DLY_MODE] = 2; p.p[DLY_MIX] = 0.3f; p.p[DLY_PING] = 1.f; p.p[DLY_TIME_L] = 0.55f; p.p[DLY_TIME_R] = 0.55f;
    p.p[REV_MIX] = 0.2f;
    out.push_back(p);

    // 11. Noise-fed S&H redraws sliders; an audio-rate LFO FMs the core.
    p.init(); name(p, "CHAOS GARDEN");
    p.p[OSC_A_STEPS] = 13; p.p[OSC_B_STEPS] = 5; p.p[OSC_B_OCT] = 1;
    applyShape(p, 0, SH_RANDOM, 3); applyShape(p, 1, SH_RANDOM, 99); p.p[OSC_XMOD] = 0.5f;
    lfo(p, 1, 0.62f, 1); lfo(p, 2, 0.4f, 5, 1);
    p.p[SH_INPUT] = 8; p.p[SH_RATE] = 0.5f; p.p[SH_GLIDE] = 0.2f;
    setMod(p, 5, S_SH, D_A_SLIDER0 + 3, 0.6f); setMod(p, 6, S_SH, D_B_DETUNE, 0.2f);
    setMod(p, 7, S_LFO1, D_PITCH, 0.08f); setMod(p, 8, S_LFO2, D_XMOD, 0.3f);
    p.p[FLT_TYPE] = FT_DELTA; p.p[FLT_CUTOFF] = 0.6f; p.p[FLT_RES] = 0.5f;
    p.p[REV_MODE] = 6; p.p[REV_MIX] = 0.5f; p.p[REV_DECAY] = 0.72f;
    out.push_back(p);

    // 12. 32-slider saws in unison pairs, Juno chorus I, bright hall.
    p.init(); name(p, "SHIMMER STRINGS");
    p.p[OSC_A_STEPS] = 32; p.p[OSC_B_STEPS] = 32; p.p[OSC_B_OCT] = 0; p.p[OSC_B_DETUNE] = 11;
    applyShape(p, 0, SH_SAW); applyShape(p, 1, SH_SAW);
    p.p[UNISON] = 2; p.p[UNI_DETUNE] = 0.4f; p.p[UNI_SPREAD] = 0.8f;
    p.p[ENV1_A] = 0.58f; p.p[ENV1_S] = 0.9f; p.p[ENV1_R] = 0.62f; p.p[FLT_CUTOFF] = 0.72f;
    p.p[CHO_ON] = 1; p.p[CHO_MODE] = 0; p.p[CHO_MIX] = 0.6f; p.p[REV_MODE] = 1; p.p[REV_MIX] = 0.4f;
    setMod(p, 5, S_PRESSURE, D_AMP, 0.3f);
    out.push_back(p);

    // 13. Pulse-width-modulated LFO sweeps the A/B mix; 480 highpass.
    p.init(); name(p, "DEEP PULSE");
    p.p[OSC_A_STEPS] = 16; p.p[OSC_A_OCT] = -1; applyShape(p, 0, SH_PULSE);
    p.p[OSC_B_STEPS] = 2; p.p[OSC_B_OCT] = -1; applyShape(p, 1, SH_SQUARE);
    lfo(p, 1, 0.3f, 4, 0, 0.3f); lfo(p, 2, 0.15f, 1, 1);
    setMod(p, 5, S_LFO1, D_A_OFFSET, 0.2f); setMod(p, 6, S_LFO2, D_LFO_PW0, 0.4f); setMod(p, 7, S_LFO2, D_MIX, 0.4f);
    p.p[FLT_TYPE] = FT_480; p.p[FLT_RESP] = 1; p.p[FLT_CUTOFF] = 0.25f; p.p[FLT_RES] = 0.4f; p.p[FLT_ENV] = 0.f;
    p.p[CHO_ON] = 1; p.p[CHO_MODE] = 1;
    out.push_back(p);

    // 14. Mono lead; stepped S&H rotates the pattern every 16th.
    p.init(); name(p, "STEP SEQ LEAD");
    p.p[VOICE_MODE] = 2; p.p[GLIDE] = 0.25f; p.p[OSC_A_STEPS] = 5; applyShape(p, 0, SH_RANDOM, 5);
    p.p[OSC_B_OCT] = 0; p.p[OSC_B_DETUNE] = 5;
    p.p[SH_INPUT] = 0; p.p[SH_SYNC] = 2; p.p[SH_DIV] = 4; lfo(p, 1, 0.31f, 5);
    setMod(p, 5, S_SH, D_A_ROTATE, 0.5f); setMod(p, 6, S_LFO2, D_PITCH, 0.006f); lfo(p, 2, 0.55f, 1);
    p.p[FLT_TYPE] = FT_Q150; p.p[FLT_CUTOFF] = 0.55f; p.p[FLT_RES] = 0.45f;
    p.p[DLY_ON] = 1; p.p[DLY_MIX] = 0.3f; p.p[DLY_MODE] = 0;
    out.push_back(p);

    // 15. Smoothed steps into a wobbly tape delay and a 1970s reverb.
    p.init(); name(p, "TAPE DREAM");
    p.p[OSC_A_STEPS] = 10; applyShape(p, 0, SH_SINE); p.p[OSC_A_GLIDE] = 0.9f;
    p.p[OSC_B_STEPS] = 6; applyShape(p, 1, SH_TRI); p.p[OSC_B_GLIDE] = 0.5f; p.p[OSC_B_OCT] = 1;
    p.p[ENV1_A] = 0.4f; p.p[ENV1_R] = 0.6f;
    p.p[DLY_ON] = 1; p.p[DLY_MODE] = 0; p.p[DLY_MIX] = 0.4f; p.p[DLY_WOW] = 0.7f; p.p[DLY_AGE] = 0.6f; p.p[DLY_FDBK] = 0.55f;
    p.p[REV_COLOR] = 0; p.p[REV_MIX] = 0.35f;
    out.push_back(p);

    // 16. The flanger with a flat battery: sputter, fuzz and gated tails.
    p.init(); name(p, "DYING BATTERY");
    p.p[OSC_A_STEPS] = 9; applyShape(p, 0, SH_SAW); p.p[OSC_B_STEPS] = 3; p.p[OSC_B_OCT] = -1;
    p.p[FLT_TYPE] = FT_440; p.p[FLT_CUTOFF] = 0.62f; p.p[FLT_RES] = 0.3f; p.p[FLT_ENV] = 0.25f;
    p.p[ENV1_D] = 0.55f; p.p[ENV1_S] = 0.5f;
    p.p[FLG_ON] = 1; p.p[FLG_STARVE] = 0.75f; p.p[FLG_REGEN] = 0.6f; p.p[FLG_SPEED] = 0.35f; p.p[FLG_WIDTH] = 0.7f;
    p.p[PRE_ON] = 1; p.p[PRE_DRIVE] = 0.3f; p.p[PRE_CHAR] = 0.2f;
    fxOrder(p, FX_PREAMP, FX_FLANGER, FX_CHORUS, FX_DELAY, FX_REVERB);
    p.p[REV_MIX] = 0.15f;
    setMod(p, 5, S_PRESSURE, D_DRIVE, 0.4f);
    out.push_back(p);

    // 17. Slow, deep FL9 sweep in stereo over a sustained pad; reverb before the flanger.
    p.init(); name(p, "JET STREAM PAD");
    p.p[OSC_A_STEPS] = 24; applyShape(p, 0, SH_SAW); p.p[OSC_B_STEPS] = 12; applyShape(p, 1, SH_TRI);
    p.p[OSC_B_OCT] = 0; p.p[OSC_B_DETUNE] = 8; p.p[OSC_NOISE] = 0.08f; p.p[NOISE_COLOR] = 0.3f;
    p.p[ENV1_A] = 0.5f; p.p[ENV1_S] = 0.9f; p.p[ENV1_R] = 0.65f; p.p[FLT_CUTOFF] = 0.7f;
    p.p[FLG_ON] = 1; p.p[FLG_SPEED] = 0.12f; p.p[FLG_WIDTH] = 0.9f; p.p[FLG_REGEN] = 0.8f; p.p[FLG_DTIME] = 0.2f;
    p.p[FLG_STEREO] = 0.8f; p.p[FLG_MIX] = 0.5f;
    fxOrder(p, FX_PREAMP, FX_REVERB, FX_FLANGER, FX_CHORUS, FX_DELAY);
    p.p[REV_MIX] = 0.35f; p.p[REV_DECAY] = 0.7f;
    out.push_back(p);

    // 18. Audio-rate LFO and bank B frequency-modulate the core; Delta growl.
    p.init(); name(p, "RING FM GROWL");
    p.p[OSC_A_STEPS] = 6; applyShape(p, 0, SH_TRI); p.p[OSC_B_STEPS] = 4; applyShape(p, 1, SH_SQUARE);
    p.p[OSC_B_OCT] = 0; p.p[OSC_MIX] = 0.2f;
    lfo(p, 1, 0.84f, 1); lfo(p, 2, 0.3f, 0, 1);
    setMod(p, 5, S_LFO1, D_PITCH, 0.12f); setMod(p, 6, S_OSC_B, D_PITCH, 0.15f);
    setMod(p, 7, S_LFO2, D_LFO_RATE0, 0.05f); setMod(p, 8, S_OSC_A, D_CUTOFF, 0.15f);
    p.p[FLT_TYPE] = FT_DELTA; p.p[FLT_CUTOFF] = 0.5f; p.p[FLT_RES] = 0.6f; p.p[FLT_DRIVE] = 1.4f;
    p.p[PRE_ON] = 1; p.p[PRE_DRIVE] = 0.25f; p.p[PRE_CHAR] = 0.8f; p.p[REV_MIX] = 0.15f;
    setMod(p, 9, S_PRESSURE, D_XMOD, 0.5f);
    out.push_back(p);

    // 19. Eight-voice unison mono lead, wide and detuned, through the hot preamp.
    p.init(); name(p, "UNISON SUPERSTACK");
    p.p[VOICE_MODE] = 2; p.p[UNISON] = 8; p.p[UNI_DETUNE] = 0.45f; p.p[UNI_SPREAD] = 1.f; p.p[GLIDE] = 0.2f;
    p.p[OSC_A_STEPS] = 12; applyShape(p, 0, SH_SAW); p.p[OSC_B_STEPS] = 12; applyShape(p, 1, SH_SAW); p.p[OSC_B_OCT] = 0;
    p.p[FLT_TYPE] = FT_Q150; p.p[FLT_CUTOFF] = 0.58f; p.p[FLT_RES] = 0.3f; p.p[FLT_ENV] = 0.3f;
    p.p[PRE_ON] = 1; p.p[PRE_DRIVE] = 0.35f; p.p[PRE_CHAR] = 0.7f;
    p.p[DLY_ON] = 1; p.p[DLY_MIX] = 0.2f; p.p[REV_MIX] = 0.2f;
    setMod(p, 5, S_PRESSURE, D_UNI_DETUNE, 0.4f);
    out.push_back(p);

    // 20. Built for the Osmose: pressure opens the filter and morphs A into B,
    //     slide tilts the sliders, per-note bend also bends the filter.
    p.init(); name(p, "OSMOSE TOUCH");
    p.p[OSC_A_STEPS] = 10; applyShape(p, 0, SH_SINE); p.p[OSC_B_STEPS] = 10; applyShape(p, 1, SH_SAW);
    p.p[OSC_B_OCT] = 0; p.p[OSC_MIX] = 0.f;
    p.p[FLT_TYPE] = FT_440; p.p[FLT_CUTOFF] = 0.4f; p.p[FLT_RES] = 0.35f; p.p[FLT_ENV] = 0.1f;
    p.p[ENV1_A] = 0.15f; p.p[ENV1_S] = 0.85f; p.p[ENV1_R] = 0.45f;
    setMod(p, 0, S_PRESSURE, D_CUTOFF, 0.45f); setMod(p, 1, S_SLIDE, D_A_TILT, 0.5f);
    setMod(p, 5, S_PRESSURE, D_MIX, 0.9f); setMod(p, 6, S_NOTEBEND, D_CUTOFF, 0.2f);
    setMod(p, 7, S_PRESSURE, D_LFO_RATE0, 0.2f); setMod(p, 8, S_LFO1, D_PITCH, 0.004f); lfo(p, 1, 0.45f, 1);
    p.p[CHO_ON] = 1; p.p[CHO_MODE] = 0; p.p[CHO_MIX] = 0.35f; p.p[REV_MIX] = 0.3f;
    out.push_back(p);

    return out;
}

// ---------------- file IO ----------------

bool savePatchFile(const Patch& p, const std::string& path) {
    FILE* f = std::fopen(path.c_str(), "w");
    if (!f) return false;
    std::fprintf(f, "# Dek8 patch\nname=%s\n", p.name);
    for (int i = 0; i < NUM_PARAMS; i++) std::fprintf(f, "%s=%.5f\n", kParams[i].key, p.p[i]);
    for (int b = 0; b < 2; b++) {
        std::fprintf(f, "sliders_%c=", b ? 'b' : 'a');
        for (int i = 0; i < kMaxSteps; i++) std::fprintf(f, "%.4f%s", p.sliders[b][i], i < kMaxSteps - 1 ? "," : "\n");
    }
    for (int i = 0; i < kNumModSlots; i++)
        std::fprintf(f, "mod%d=%d,%d,%.4f\n", i, p.mod[i].src, p.mod[i].dst, p.mod[i].amount);
    std::fclose(f);
    return true;
}

bool loadPatchFile(Patch& p, const std::string& path) {
    FILE* f = std::fopen(path.c_str(), "r");
    if (!f) return false;
    p.init();
    for (auto& m : p.mod) m = ModSlot{};
    char line[1024];
    while (std::fgets(line, sizeof line, f)) {
        if (line[0] == '#') continue;
        char* eq = std::strchr(line, '=');
        if (!eq) continue;
        *eq = 0;
        const char* key = line;
        char* val = eq + 1;
        val[std::strcspn(val, "\r\n")] = 0;
        if (!std::strcmp(key, "name")) { std::snprintf(p.name, sizeof p.name, "%s", val); continue; }
        if (!std::strncmp(key, "sliders_", 8)) {
            int b = key[8] == 'b' ? 1 : 0;
            char* tok = std::strtok(val, ",");
            for (int i = 0; tok && i < kMaxSteps; i++, tok = std::strtok(nullptr, ","))
                p.sliders[b][i] = std::min(1.f, std::max(0.f, (float)std::atof(tok)));
            continue;
        }
        if (!std::strncmp(key, "mod", 3) && std::isdigit((unsigned char)key[3])) {
            int slot = std::atoi(key + 3), s = 0, d = 0;
            float a = 0;
            if (slot >= 0 && slot < kNumModSlots && std::sscanf(val, "%d,%d,%f", &s, &d, &a) == 3) {
                if (s >= 0 && s < S_COUNT && d >= 0 && d < D_COUNT)
                    p.mod[slot] = {(uint8_t)s, (uint8_t)d, std::min(1.f, std::max(-1.f, a))};
            }
            continue;
        }
        for (int i = 0; i < NUM_PARAMS; i++)
            if (!std::strcmp(key, kParams[i].key)) { p.p[i] = clampParam(i, (float)std::atof(val)); break; }
    }
    std::fclose(f);
    return true;
}

static std::string slotPath(const std::string& dir, int slot) {
    char b[32];
    std::snprintf(b, sizeof b, "/user%02d.dek8", slot + 1);
    return dir + b;
}

void PresetBank::build(const std::string& dir) {
    userDir = dir;
    patches = factory();
    patches.resize(kNumFactory);
    isUser.assign(kNumPresets, false);
    isEmpty.assign(kNumPresets, false);
    std::error_code ec;
    fs::create_directories(dir, ec);
    for (int s = 0; s < kNumUser; s++) {
        Patch p;
        int i = kNumFactory + s;
        isUser[i] = true;
        if (loadPatchFile(p, slotPath(dir, s))) {
            patches.push_back(p);
        } else {
            p.init();
            std::snprintf(p.name, sizeof p.name, "USER %02d", s + 1);
            patches.push_back(p);
            isEmpty[i] = true;
        }
    }
}

int PresetBank::find(const char* n) const {
    for (size_t i = 0; i < patches.size(); i++)
        if (!isEmpty[i] && !std::strcmp(patches[i].name, n)) return (int)i;
    return -1;
}

bool PresetBank::isFactoryName(const char* n) {
    static std::vector<Patch> f = factory();
    for (auto& p : f) if (!std::strcmp(p.name, n)) return true;
    return !std::strcmp(n, "INIT") || !std::strcmp(n, "RANDOM");
}

bool PresetBank::saveUser(int slot, const Patch& p) {
    if (slot < 0 || slot >= kNumUser) return false;
    if (!savePatchFile(p, slotPath(userDir, slot))) return false;
    patches[kNumFactory + slot] = p;
    isEmpty[kNumFactory + slot] = false;
    return true;
}

bool PresetBank::clearUser(int slot) {
    if (slot < 0 || slot >= kNumUser) return false;
    std::error_code ec;
    fs::remove(slotPath(userDir, slot), ec);
    Patch p;
    p.init();
    std::snprintf(p.name, sizeof p.name, "USER %02d", slot + 1);
    patches[kNumFactory + slot] = p;
    isEmpty[kNumFactory + slot] = true;
    return true;
}
