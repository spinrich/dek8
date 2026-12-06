#include "params.h"
#include <cmath>
#include <cstdio>
#include <cstring>

const char* const kLfoModeNames[] = {"RETRIG", "FREE", "GLOBAL"};
const char* const kLfoStepNames[] = {"SMOOTH", "STEPPED"};
const char* const kVoiceModeNames[] = {"POLY", "MONO", "LEGATO"};
const char* const kFilterNames[] = {"MOTM 440", "MOTM 480", "DELTA", "Q150"};
const char* const kRespNames[] = {"LOW PASS", "ALT"};   // ALT = high pass (480) / band pass (Delta)
const char* const kShInputNames[] = {"LFO 1", "LFO 2", "LFO 3", "LFO 4", "LFO 5", "LFO 6", "LFO 7", "LFO 8",
                                     "NOISE", "OSC A", "OSC B", "ENV 2", "ENV 3"};
const char* const kShSyncNames[] = {"FREE", "KEY", "MIDI CLK", "LFO 1", "LFO 2", "LFO 3", "LFO 4",
                                    "LFO 5", "LFO 6", "LFO 7", "LFO 8"};
const char* const kShDivNames[] = {"1/1", "1/2", "1/4", "1/8", "1/16", "1/32", "1/4T", "1/8T", "1/16T"};
const char* const kOffOnNames[] = {"OFF", "ON"};
const char* const kBypassNames[] = {"BYPASS", "ON"};
const char* const kFxNames[] = {"PREAMP", "FLANGER", "CHORUS", "DELAY", "REVERB"};
const char* const kChorusNames[] = {"I", "II", "I+II"};
const char* const kDelayModeNames[] = {"TAPE", "BBD", "DIGITAL"};
const char* const kReverbModeNames[] = {"CONCERT", "BRIGHT HALL", "PLATE", "ROOM",
                                        "CHAMBER", "RANDOM SPACE", "CHAOTIC HALL"};
const char* const kReverbColorNames[] = {"1970S", "1980S", "NOW"};

const ParamInfo kParams[NUM_PARAMS] = {
#define X(id, key, label, mn, mx, def, kind, unit, en) {key, label, (float)(mn), (float)(mx), (float)(def), kind, unit, en},
    DEK8_PARAMS(X)
#undef X
};

const char* const kSourceNames[S_COUNT] = {
    "---", "LFO 1", "LFO 2", "LFO 3", "LFO 4", "LFO 5", "LFO 6", "LFO 7", "LFO 8",
    "ENV 1", "ENV 2", "ENV 3", "S+H", "OSC A", "OSC B", "NOISE",
    "VELOCITY", "KEY", "PRESSURE", "SLIDE", "NOTE BEND", "MOD WHEEL",
    "R-STICK X", "R-STICK Y", "RANDOM", "VOICE #", "UNISON #"
};

std::string destName(int d) {
    static const char* const names[] = {
        "---", "PITCH", "MIX A/B", "NOISE", "CUTOFF", "AMP",
        "OSC LEVEL", "DETUNE B", "PHASE B", "B>CORE FM", "OCTAVE A", "OCTAVE B",
        "SMOOTH A", "SMOOTH B", "SLIDERS A", "SLIDERS B", "TILT A", "TILT B",
        "ROTATE A", "ROTATE B", "DEPTH A", "DEPTH B", "OFFSET A", "OFFSET B",
        "RESONANCE", "DRIVE", "440 POLES", "PAN", "S+H RATE", "S+H SLEW", "UNI DETUNE"
    };
    char buf[32];
    if (d < 0 || d >= D_COUNT) return "?";
    if (d < D_LFO_RATE0) return names[d];
    if (d < D_LFO_SHAPE0) { snprintf(buf, sizeof buf, "LFO%d RATE", d - D_LFO_RATE0 + 1); return buf; }
    if (d < D_LFO_PW0) { snprintf(buf, sizeof buf, "LFO%d SHAPE", d - D_LFO_SHAPE0 + 1); return buf; }
    if (d < D_A_SLIDER0) { snprintf(buf, sizeof buf, "LFO%d PW", d - D_LFO_PW0 + 1); return buf; }
    if (d < D_B_SLIDER0) snprintf(buf, sizeof buf, "A SLIDER %d", d - D_A_SLIDER0 + 1);
    else snprintf(buf, sizeof buf, "B SLIDER %d", d - D_B_SLIDER0 + 1);
    return buf;
}

bool isBankBParam(int id) {
    return id == OSC_B_OCT || id == OSC_B_STEPS || id == OSC_B_GLIDE || id == OSC_B_DETUNE || id == OSC_B_PHASE;
}

void Patch::init() {
    std::memset((void*)this, 0, sizeof(Patch));
    std::snprintf(name, sizeof name, "INIT");
    for (int i = 0; i < NUM_PARAMS; i++) p[i] = kParams[i].def;
    for (int b = 0; b < 2; b++)
        for (int i = 0; i < kMaxSteps; i++)
            sliders[b][i] = 1.f - (float)(i % 10) / 9.f;   // descending staircase saw over 10 steps
    for (auto& m : mod) m = ModSlot{};
    // routings so the Osmose and the handheld's controls always do something
    mod[0] = {S_PRESSURE, D_CUTOFF, 0.25f};
    mod[1] = {S_SLIDE, D_A_TILT, 0.4f};
    mod[2] = {S_MODWHEEL, D_MIX, 0.5f};
    mod[3] = {S_JOY_X, D_CUTOFF, 0.35f};
    mod[4] = {S_JOY_Y, D_A_ROTATE, 0.5f};
}

void morphPatches(const Patch& a, const Patch& b, float t, int fxFrom, EffectivePatch& out) {
    for (int i = 0; i < NUM_PARAMS; i++) {
        const ParamInfo& pi = kParams[i];
        float va = a.p[i], vb = b.p[i];
        if (i >= FX_FIRST && i <= FX_LAST) { out.p[i] = fxFrom ? vb : va; continue; }
        switch (pi.kind) {
            // Integer parameters stay continuous while morphing where the DSP can use the
            // in-between value (octaves glide, coarse tune glides); slider counts round.
            case K_CONT: case K_INT: out.p[i] = va + (vb - va) * t; break;
            case K_ENUM: out.p[i] = t < 0.5f ? va : vb; break;
        }
    }
    for (int bk = 0; bk < 2; bk++)
        for (int i = 0; i < kMaxSteps; i++)
            out.sliders[bk][i] = a.sliders[bk][i] + (b.sliders[bk][i] - a.sliders[bk][i]) * t;
    // Matrix: both presets' routings fade against each other, so nothing jumps.
    for (int i = 0; i < kNumModSlots; i++) {
        out.mod[i] = a.mod[i];
        out.mod[i].amount *= (1.f - t);
        out.mod[i + kNumModSlots] = b.mod[i];
        out.mod[i + kNumModSlots].amount *= t;
    }
    out.fltType[0] = (int)a.p[FLT_TYPE]; out.fltType[1] = (int)b.p[FLT_TYPE];
    out.fltResp[0] = (int)a.p[FLT_RESP]; out.fltResp[1] = (int)b.p[FLT_RESP];
    if (out.fltType[0] == out.fltType[1] && out.fltResp[0] == out.fltResp[1]) out.fltBlend = 0.f;
    else out.fltBlend = t;
}

float cutoffHz(float v) { return 20.f * std::pow(1000.f, v); }
float envSeconds(float v) { return 0.001f * std::pow(10000.f, v); }
float lfoHz(float v) { return 0.01f * std::pow(200000.f, v); }
float delayMs(float v) { return 10.f * std::pow(200.f, v); }
float decaySeconds(float v) { return 0.2f * std::pow(100.f, v); }
float bassMult(float v) { return 0.25f * std::pow(16.f, v); }
float flangerHz(float v) { return 0.05f * std::pow(200.f, v); }
float flangerMs(float v) { return 0.25f * std::pow(32.f, v); }
float uniDetuneCents(float v) { return 60.f * v * v; }
float shDivBeats(int div) {
    static const float beats[] = {4.f, 2.f, 1.f, 0.5f, 0.25f, 0.125f, 2.f / 3.f, 1.f / 3.f, 1.f / 6.f};
    return beats[div < 0 ? 0 : (div > 8 ? 8 : div)];
}

static std::string fmtHz(float hz) {
    char b[32];
    if (hz >= 1000.f) snprintf(b, sizeof b, "%.2f KHZ", hz / 1000.f);
    else if (hz >= 100.f) snprintf(b, sizeof b, "%.0f HZ", hz);
    else if (hz >= 1.f) snprintf(b, sizeof b, "%.2f HZ", hz);
    else snprintf(b, sizeof b, "%.3f HZ", hz);
    return b;
}
static std::string fmtSec(float s) {
    char b[32];
    if (s < 1.f) snprintf(b, sizeof b, "%.0f MS", s * 1000.f);
    else snprintf(b, sizeof b, "%.2f S", s);
    return b;
}

std::string formatParam(int id, float v) {
    const ParamInfo& pi = kParams[id];
    char b[48];
    switch (pi.unit) {
        case U_PCT: snprintf(b, sizeof b, "%.0f%%", (v - pi.min) / (pi.max - pi.min) * 100.f); break;
        case U_BIP: snprintf(b, sizeof b, "%+.0f%%", v * 100.f); break;
        case U_OCT: snprintf(b, sizeof b, "%+d OCT", (int)std::lround(v)); break;
        case U_INT: snprintf(b, sizeof b, "%d", (int)std::lround(v)); break;
        case U_SEMI: snprintf(b, sizeof b, "%+d ST", (int)std::lround(v)); break;
        case U_CENTS: snprintf(b, sizeof b, "%+.0f CT", v); break;
        case U_PHASE: snprintf(b, sizeof b, "%.0f DEG", v * 360.f); break;
        case U_CUTOFF: return fmtHz(cutoffHz(v));
        case U_GAIN: snprintf(b, sizeof b, "X%.2f", v); break;
        case U_POLES: snprintf(b, sizeof b, "%.1f POLE", v); break;
        case U_ENVT: return fmtSec(envSeconds(v));
        case U_LFOHZ: return fmtHz(lfoHz(v));
        case U_SHAPE: {
            static const char* w[] = {"TRIANGLE", "SINE", "RAMP", "SAW", "PULSE", "RANDOM"};
            int i = (int)std::floor(v);
            float f = v - i;
            if (i >= 5) return "RANDOM";
            if (f < 0.05f) return w[i];
            if (f > 0.95f) return w[i + 1];
            snprintf(b, sizeof b, "%.3s>%.3s", w[i], w[i + 1]);
            break;
        }
        case U_GLIDE: return fmtSec(v * v * 2.f);
        case U_PAN:
            if (std::fabs(v) < 0.02f) return "CENTER";
            snprintf(b, sizeof b, "%s %.0f%%", v < 0 ? "L" : "R", std::fabs(v) * 100.f);
            break;
        case U_DLYMS: snprintf(b, sizeof b, "%.0f MS", delayMs(v)); break;
        case U_PREDLY: snprintf(b, sizeof b, "%.0f MS", v * 250.f); break;
        case U_DECAY: return fmtSec(decaySeconds(v));
        case U_BASSX: snprintf(b, sizeof b, "X%.2f", bassMult(v)); break;
        case U_FLGSPD: return fmtHz(flangerHz(v));
        case U_FLGMS: snprintf(b, sizeof b, "%.2f MS", flangerMs(v)); break;
        case U_UNIDET: snprintf(b, sizeof b, "%.1f CT", uniDetuneCents(v)); break;
        case U_ENUM: {
            int i = (int)std::lround(v);
            if (i < 0) i = 0;
            if (i > (int)pi.max) i = (int)pi.max;
            return pi.enumNames ? pi.enumNames[i] : "?";
        }
    }
    return b;
}

float paramStep(int id, bool fine) {
    const ParamInfo& pi = kParams[id];
    if (pi.kind != K_CONT) return 1.f;
    float range = pi.max - pi.min;
    return range * (fine ? 0.002f : 0.02f);
}

float clampParam(int id, float v) {
    const ParamInfo& pi = kParams[id];
    if (v < pi.min) v = pi.min;
    if (v > pi.max) v = pi.max;
    if (pi.kind != K_CONT) v = std::round(v);
    return v;
}
