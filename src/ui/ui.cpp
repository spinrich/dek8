// UI logic: settings, page layouts, navigation and editing. Drawing is in ui_draw.cpp.
#include "ui.h"
#include "../midi.h"
#include <cmath>
#include <cstdio>
#include <cstring>
#include <cstdlib>
#include <algorithm>

struct ScaleDef { const char* name; int n; int steps[12]; };
static const ScaleDef kScales[] = {
    {"MAJOR", 7, {0, 2, 4, 5, 7, 9, 11}},
    {"MINOR", 7, {0, 2, 3, 5, 7, 8, 10}},
    {"DORIAN", 7, {0, 2, 3, 5, 7, 9, 10}},
    {"PHRYGIAN", 7, {0, 1, 3, 5, 7, 8, 10}},
    {"LYDIAN", 7, {0, 2, 4, 6, 7, 9, 11}},
    {"MIXOLYDIAN", 7, {0, 2, 4, 5, 7, 9, 10}},
    {"PENTA MAJOR", 5, {0, 2, 4, 7, 9}},
    {"PENTA MINOR", 5, {0, 3, 5, 7, 10}},
    {"HIRAJOSHI", 5, {0, 2, 3, 7, 8}},
    {"IN-SEN", 5, {0, 1, 5, 7, 10}},
    {"WHOLE TONE", 6, {0, 2, 4, 6, 8, 10}},
    {"CHROMATIC", 12, {0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11}},
};
static const int kNumScales = sizeof(kScales) / sizeof(kScales[0]);
static const char* const kNoteNames[12] = {"C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"};
static const char kNameChars[] = " ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789-+#&/.";

static float dead(float v) {
    const float dz = 0.18f;
    if (std::fabs(v) < dz) return 0.f;
    return (v - (v > 0 ? dz : -dz)) / (1.f - dz);
}

// ======================================================================
// setup / settings
// ======================================================================

bool Ui::init(SDL_Renderer* r, Synth* s, SDL_AudioDeviceID d, PresetBank* b, const std::string& path) {
    synth = s; dev = d; bank = b; settingsPath = path;
    if (!g.init(r)) return false;
    loadSettings();
    return true;
}

void Ui::shutdown() { freeSkin(); g.shutdown(); }

void Ui::loadSettings() {
    presetA = 0;
    presetB = 3;
    float morph = 0.f;
    int fxFrom = 0, mpe = 1;
    FILE* f = std::fopen(settingsPath.c_str(), "r");
    if (f) {
        char line[256];
        while (std::fgets(line, sizeof line, f)) {
            char* eq = std::strchr(line, '=');
            if (!eq) continue;
            *eq = 0;
            char* v = eq + 1;
            v[std::strcspn(v, "\r\n")] = 0;
            int iv = std::atoi(v);
            if (!std::strcmp(line, "skin")) skin = std::max(0, std::min(kNumSkins - 1, iv));
            else if (!std::strcmp(line, "scale")) scale = std::max(0, std::min(kNumScales - 1, iv));
            else if (!std::strcmp(line, "root")) root = std::max(0, std::min(11, iv));
            else if (!std::strcmp(line, "octave")) keysOct = std::max(1, std::min(7, iv));
            else if (!std::strcmp(line, "morph")) morph = std::max(0.f, std::min(1.f, (float)std::atof(v)));
            else if (!std::strcmp(line, "fxfrom")) fxFrom = iv ? 1 : 0;
            else if (!std::strcmp(line, "mpe")) mpe = iv ? 1 : 0;
            else if (!std::strcmp(line, "morphcc")) morphCc = std::max(0, std::min(31, iv));
            else if (!std::strcmp(line, "usbhost")) usbHost = iv ? 1 : 0;
            else if (!std::strcmp(line, "presetA") && iv >= 0 && iv < kNumPresets) presetA = iv;
            else if (!std::strcmp(line, "presetB") && iv >= 0 && iv < kNumPresets) presetB = iv;
        }
        std::fclose(f);
    }
    lock();
    synth->patchA = bank->patches[presetA];
    synth->patchB = bank->patches[presetB];
    synth->morph = morph;
    synth->fxFrom = fxFrom;
    synth->mpe = mpe != 0;
    unlock();
    if (usbHost) setUsbPortHost(true);   // COMPUTER is the firmware's own mode: leave it alone
}

void Ui::saveSettings() {
    FILE* f = std::fopen(settingsPath.c_str(), "w");
    if (!f) return;
    std::fprintf(f, "skin=%d\nscale=%d\nroot=%d\noctave=%d\nmorph=%.4f\nfxfrom=%d\nmpe=%d\nmorphcc=%d\npresetA=%d\npresetB=%d\nusbhost=%d\n",
                 skin, scale, root, keysOct, synth->morph, synth->fxFrom, synth->mpe ? 1 : 0, morphCc, presetA, presetB, usbHost);
    std::fclose(f);
}

void Ui::setMorphFromMidi(float v) { lock(); synth->morph = dsp::clampf(v, 0.f, 1.f); unlock(); }

// ======================================================================
// control layout
// ======================================================================

void Ui::knob(int param, int cx, int cy, int r) {
    Ctrl c{C_KNOB, cx - r - 16, cy - r - 20, 2 * r + 32, 2 * r + 44};
    c.a = param; c.r = r;
    c.label = kParams[param].label;
    ctrls.push_back(c);
}

void Ui::enumBox(int param, int x, int y, int w, int h) {
    Ctrl c{C_ENUM, x, y, w, h};
    c.a = param;
    c.label = kParams[param].label;
    ctrls.push_back(c);
}

void Ui::radio(int param, int value, int x, int y, int w, int h, const char* label) {
    Ctrl c{C_RADIO, x, y, w, h};
    c.a = param; c.b = value; c.label = label;
    ctrls.push_back(c);
}

void Ui::toggle(int param, int x, int y, int w, int h) {
    Ctrl c{C_TOGGLE, x, y, w, h};
    c.a = param; c.label = kParams[param].label;
    ctrls.push_back(c);
}

void Ui::addButton(int action, int x, int y, int w, int h, const char* label) {
    Ctrl c{C_BUTTON, x, y, w, h};
    c.a = action; c.label = label;
    ctrls.push_back(c);
}

void Ui::build() {
    ctrls.clear();
    switch (page) {
        case P_OSC: buildOsc(); break;
        case P_FILTER: buildFilter(); break;
        case P_ENV: buildEnv(); break;
        case P_LFO: buildLfo(); break;
        case P_MATRIX: buildMatrix(); break;
        case P_VOICES: buildVoices(); break;
        case P_FX1: buildFx1(); break;
        case P_FX2: buildFx2(); break;
        case P_PRESETS: buildPresets(); break;
    }
    if (focus[page] >= (int)ctrls.size()) focus[page] = (int)ctrls.size() - 1;
    if (focus[page] < 0) focus[page] = 0;
}

// slider area of each bank (shared with ui_draw.cpp through these numbers)
static const int kSlX0 = 340, kSlX1 = 1004;

void Ui::buildOsc() {
    for (int b = 0; b < 2; b++) {
        int top = 56 + b * 342;
        Ctrl oc{C_OCTAVE, 18, top + 36, 50, 270};
        oc.a = b ? OSC_B_OCT : OSC_A_OCT;
        oc.label = b ? "OCTAVE B" : "OCTAVE A";
        ctrls.push_back(oc);
        const int colX[3] = {122, 206, 290};
        const int rowY[2] = {top + 92, top + 206};
        const int knobsA[6] = {OSC_A_STEPS, OSC_A_GLIDE, OSC_MIX, OSC_TUNE, OSC_FINE, OSC_LEVEL};
        const int knobsB[6] = {OSC_B_STEPS, OSC_B_GLIDE, OSC_B_DETUNE, OSC_B_PHASE, OSC_XMOD, OSC_NOISE};
        for (int i = 0; i < 6; i++) knob(b ? knobsB[i] : knobsA[i], colX[i % 3], rowY[i / 3], 25);
        addButton(b ? A_SHAPE_B : A_SHAPE_A, 84, top + 280, 244, 34, "SHAPE");
    }
    // sliders last so knob focus indices stay stable when the slider count changes
    for (int b = 0; b < 2; b++) {
        int top = 56 + b * 342;
        int N = (int)std::lround(T().p[b ? OSC_B_STEPS : OSC_A_STEPS]);
        N = std::max(2, std::min(kMaxSteps, N));
        float sp = (float)(kSlX1 - kSlX0) / N;
        for (int i = 0; i < N; i++) {
            Ctrl c{C_SLIDER, kSlX0 + (int)(i * sp), top + 30, (int)sp, 300};
            c.a = b; c.b = i;
            ctrls.push_back(c);
        }
    }
}

void Ui::buildFilter() {
    static const char* types[4] = {"MOTM 440", "MOTM 480", "DELTA", "Q150"};
    for (int i = 0; i < 4; i++) radio(FLT_TYPE, i, 24 + i * 146, 92, 136, 36, types[i]);
    int t = (int)T().p[FLT_TYPE];
    const char* alt = t == FT_480 ? "HIGH PASS" : (t == FT_DELTA ? "BAND PASS" : "(LP ONLY)");
    radio(FLT_RESP, 0, 24, 150, 136, 36, "LOW PASS");
    radio(FLT_RESP, 1, 170, 150, 136, 36, alt);
    knob(FLT_CUTOFF, 110, 316, 44);
    knob(FLT_RES, 250, 250); knob(FLT_DRIVE, 340, 250); knob(FLT_SLOPE, 430, 250); knob(NOISE_COLOR, 520, 250);
    knob(FLT_KEYTRK, 250, 364); knob(FLT_ENV, 340, 364); knob(FLT_VEL, 430, 364);
    const int e1[] = {ENV1_A, ENV1_D, ENV1_S, ENV1_R, AMP_VEL};
    for (int i = 0; i < 5; i++) knob(e1[i], 74 + i * 108, 560, 28);
}

void Ui::buildEnv() {
    const int e2[] = {ENV2_A, ENV2_D, ENV2_S, ENV2_R};
    const int e3[] = {ENV3_A, ENV3_D, ENV3_S, ENV3_R};
    for (int i = 0; i < 4; i++) knob(e2[i], 76 + i * 118, 146);
    for (int i = 0; i < 4; i++) knob(e3[i], 584 + i * 118, 146);
    enumBox(SH_INPUT, 26, 446, 170);
    enumBox(SH_SYNC, 26, 530, 170);
    enumBox(SH_DIV, 26, 614, 170);
    knob(SH_RATE, 300, 492, 30);
    knob(SH_GLIDE, 300, 634, 30);
}

void Ui::buildLfo() {
    for (int k = 0; k < kNumLfos; k++) {
        int base = LFO1_RATE + k * kLfoStride;
        int y0 = 62 + k * 84;
        knob(base + 0, 190, y0 + 42, 16);
        knob(base + 1, 284, y0 + 42, 16);
        knob(base + 2, 378, y0 + 42, 16);
        enumBox(base + 3, 444, y0 + 28, 126, 36);
        enumBox(base + 4, 582, y0 + 28, 126, 36);
    }
}

void Ui::buildMatrix() {
    for (int s = 0; s < kNumModSlots; s++) {
        int col = s / 8, row = s % 8;
        int x0 = 12 + col * 506, y = 100 + row * 79;
        Ctrl src{C_MODSRC, x0 + 44, y, 150, 44}; src.a = s; src.label = "SOURCE";
        Ctrl dst{C_MODDST, x0 + 204, y, 172, 44}; dst.a = s; dst.label = "DESTINATION";
        Ctrl amt{C_MODAMT, x0 + 386, y, 106, 44}; amt.a = s; amt.label = "DEPTH";
        ctrls.push_back(src); ctrls.push_back(dst); ctrls.push_back(amt);
    }
}

void Ui::buildVoices() {
    toggle(PAN_ON, 896, 110, 104, 40);
    for (int i = 0; i < kNumVoices; i++) knob(PAN1 + i, 72 + i * 124, 380, 24);
    enumBox(VOICE_MODE, 24, 494, 170);
    knob(UNISON, 290, 530); knob(UNI_DETUNE, 382, 530); knob(UNI_SPREAD, 474, 530); knob(GLIDE, 566, 530);
    knob(DRIFT, 290, 656); knob(BEND_RANGE, 382, 656); knob(MPE_RANGE, 474, 656); knob(MASTER, 566, 656);
}

void Ui::buildFx1() {
    for (int s = 0; s < kNumFx; s++) {
        Ctrl c{C_FXSLOT, 128 + s * 166, 96, 146, 50};
        c.a = s; c.label = "FX SLOT";
        ctrls.push_back(c);
    }
    toggle(PRE_ON, 24, 210);
    knob(PRE_DRIVE, 92, 330, 30); knob(PRE_CHAR, 250, 330, 30);
    knob(PRE_TONE, 92, 470, 30); knob(PRE_LEVEL, 250, 470, 30);
    toggle(FLG_ON, 362, 210);
    knob(FLG_SPEED, 430, 314); knob(FLG_WIDTH, 590, 314);
    knob(FLG_REGEN, 430, 424); knob(FLG_DTIME, 590, 424);
    knob(FLG_STEREO, 430, 534); knob(FLG_MIX, 590, 534);
    knob(FLG_STARVE, 430, 650);
    toggle(CHO_ON, 700, 210);
    static const char* modes[3] = {"I", "II", "I+II"};
    for (int i = 0; i < 3; i++) radio(CHO_MODE, i, 702 + i * 102, 300, 94, 44, modes[i]);
    knob(CHO_HISS, 772, 470, 30); knob(CHO_MIX, 930, 470, 30);
}

void Ui::buildFx2() {
    toggle(DLY_ON, 24, 96, 150);
    enumBox(DLY_MODE, 24, 176, 150);
    const int d[] = {DLY_TIME_L, DLY_TIME_R, DLY_FDBK, DLY_WOW, DLY_AGE, DLY_LOWCUT, DLY_HICUT, DLY_PING, DLY_DIFF, DLY_MIX};
    for (int i = 0; i < 10; i++) knob(d[i], 290 + (i % 5) * 150, i < 5 ? 152 : 284);
    toggle(REV_ON, 24, 402, 150);
    enumBox(REV_MODE, 24, 482, 170);
    enumBox(REV_COLOR, 24, 562, 170);
    const int r[] = {REV_PREDLY, REV_DECAY, REV_SIZE, REV_ATTACK, REV_EDIFF, REV_LDIFF,
                     REV_MODRATE, REV_MODDEPTH, REV_HICUT, REV_LOWCUT, REV_BASS, REV_MIX};
    for (int i = 0; i < 12; i++) knob(r[i], 282 + (i % 6) * 124, i < 6 ? 462 : 610);
}

void Ui::buildPresets() {
    for (int i = 0; i < kNumPresets; i++) {
        int col = i / kNumFactory, row = i % kNumFactory;
        Ctrl c{C_PRESET, 16 + col * 256, 96 + row * 31, 248, 29};
        c.a = i;
        ctrls.push_back(c);
    }
    Ctrl mo{C_MORPH, 560, 106, 432, 72}; mo.label = "CROSSFADER"; ctrls.push_back(mo);
    Ctrl tg{C_TARGET, 556, 230, 210, 40}; tg.label = "EDIT"; ctrls.push_back(tg);
    Ctrl ff{C_FXFROM, 786, 230, 210, 40}; ff.label = "EFFECTS FROM"; ctrls.push_back(ff);
    Ctrl nm{C_NAME, 556, 306, 440, 40}; nm.label = "NAME (A: EDIT)"; ctrls.push_back(nm);
    Ctrl ss{C_SAVESLOT, 556, 378, 210, 40}; ss.label = "SAVE TO SLOT"; ctrls.push_back(ss);
    addButton(A_SAVE, 786, 378, 210, 40, "SAVE");
    addButton(A_INIT, 556, 432, 210, 36, "INIT");
    addButton(A_RANDOM, 786, 432, 210, 36, "RANDOMIZE");
    addButton(A_COPY_AB, 556, 478, 210, 36, "COPY A>B");
    addButton(A_COPY_BA, 786, 478, 210, 36, "COPY B>A");
    addButton(A_SWAP, 556, 524, 210, 36, "SWAP A/B");
    addButton(A_CLEAR_SLOT, 786, 524, 210, 36, "CLEAR SLOT");
    Ctrl sk{C_SKIN, 556, 596, 140, 38}; sk.label = "SKIN"; ctrls.push_back(sk);
    Ctrl mp{C_MPE, 706, 596, 140, 38}; mp.label = "MIDI MODE"; ctrls.push_back(mp);
    Ctrl us{C_USB, 856, 596, 140, 38}; us.label = "USB PORT"; ctrls.push_back(us);
    Ctrl sc{C_SCALE, 556, 662, 210, 38}; sc.label = "KEYS SCALE"; ctrls.push_back(sc);
    Ctrl rt{C_ROOT, 786, 662, 210, 38}; rt.label = "KEYS ROOT"; ctrls.push_back(rt);
}

// ======================================================================
// values
// ======================================================================

Ctrl* Ui::focused() {
    if (ctrls.empty()) return nullptr;
    int f = std::max(0, std::min((int)ctrls.size() - 1, focus[page]));
    return &ctrls[f];
}

float Ui::norm(const Ctrl& c) {
    switch (c.type) {
        case C_KNOB: case C_ENUM: case C_OCTAVE: {
            const ParamInfo& pi = kParams[c.a];
            return (P(c.a).p[c.a] - pi.min) / (pi.max - pi.min);
        }
        case C_SLIDER: return T().sliders[c.a][c.b];
        case C_MODAMT: return (T().mod[c.a].amount + 1.f) * 0.5f;
        case C_MORPH: return synth->morph;
        default: return 0.f;
    }
}

std::string Ui::valueText(const Ctrl& c) {
    char b[64];
    switch (c.type) {
        case C_KNOB: case C_ENUM: case C_OCTAVE: case C_TOGGLE: return formatParam(c.a, P(c.a).p[c.a]);
        case C_RADIO: return c.label;
        case C_SLIDER: std::snprintf(b, sizeof b, "%+.2f V", (T().sliders[c.a][c.b] * 2.f - 1.f) * 5.f); return b;
        case C_MODSRC: return kSourceNames[T().mod[c.a].src];
        case C_MODDST: return destName(T().mod[c.a].dst);
        case C_MODAMT: std::snprintf(b, sizeof b, "%+.1f%%", T().mod[c.a].amount * 100.f); return b;
        case C_PRESET: return bank->isEmpty[c.a] ? "-- EMPTY --" : bank->patches[c.a].name;
        case C_MORPH: std::snprintf(b, sizeof b, "%.1f%%", synth->morphValue() * 100.f); return b;
        case C_TARGET: return target ? "PATCH B" : "PATCH A";
        case C_FXFROM: return synth->fxFrom ? "PATCH B" : "PATCH A";
        case C_MPE: return synth->mpe ? "MPE" : "SINGLE CH";
        case C_USB: return usbHost ? "KEYBOARD" : "COMPUTER";
        case C_SKIN: return kSkins[skin].name;
        case C_SCALE: return kScales[scale].name;
        case C_ROOT: return kNoteNames[root];
        case C_NAME: return T().name;
        case C_SAVESLOT: {
            int i = kNumFactory + saveSlot;
            std::snprintf(b, sizeof b, "U%02d %s", saveSlot + 1, bank->isEmpty[i] ? "(EMPTY)" : bank->patches[i].name);
            return b;
        }
        case C_FXSLOT: return kFxNames[(int)P(FX_ORDER1).p[FX_ORDER1 + c.a]];
        case C_BUTTON:
            if (c.a == A_SHAPE_A || c.a == A_SHAPE_B) {
                std::snprintf(b, sizeof b, "SHAPE: %s", kShapeNames[shapeIdx[c.a == A_SHAPE_B]]);
                return b;
            }
            return c.label;
    }
    return "";
}

std::string Ui::labelText(const Ctrl& c) {
    char b[64];
    switch (c.type) {
        case C_SLIDER: std::snprintf(b, sizeof b, "BANK %c SLIDER %d", c.a ? 'B' : 'A', c.b + 1); return b;
        case C_MODSRC: case C_MODDST: case C_MODAMT:
            std::snprintf(b, sizeof b, "SLOT %d %s", c.a + 1, c.label); return b;
        case C_PRESET:
            if (c.a < kNumFactory) std::snprintf(b, sizeof b, "FACTORY %02d", c.a + 1);
            else std::snprintf(b, sizeof b, "USER %02d", c.a - kNumFactory + 1);
            return b;
        case C_FXSLOT: std::snprintf(b, sizeof b, "CHAIN SLOT %d", c.a + 1); return b;
        case C_KNOB: case C_ENUM: case C_TOGGLE: case C_RADIO:
            if (c.a >= LFO1_RATE && c.a < LFO1_RATE + kNumLfos * kLfoStride) {
                std::snprintf(b, sizeof b, "LFO %d %s", (c.a - LFO1_RATE) / kLfoStride + 1, kParams[c.a].label);
                return b;
            }
            if (c.a >= ENV2_A && c.a <= ENV2_R) { std::snprintf(b, sizeof b, "ENV 2 %s", kParams[c.a].label); return b; }
            if (c.a >= ENV3_A && c.a <= ENV3_R) { std::snprintf(b, sizeof b, "ENV 3 %s", kParams[c.a].label); return b; }
            if (c.a >= ENV1_A && c.a <= ENV1_R) { std::snprintf(b, sizeof b, "ENV 1 %s", kParams[c.a].label); return b; }
            if (c.a >= SH_INPUT && c.a <= SH_GLIDE) { std::snprintf(b, sizeof b, "S+H %s", kParams[c.a].label); return b; }
            return kParams[c.a].label;
        default: return c.label ? c.label : "";
    }
}

// Choosing an effect for a chain slot swaps it with the slot that held it, so the
// chain is always a permutation of the five effects.
void Ui::setFxSlot(int slot, int fx) {
    Patch& p = P(FX_ORDER1);
    int cur = (int)p.p[FX_ORDER1 + slot];
    for (int s = 0; s < kNumFx; s++)
        if ((int)p.p[FX_ORDER1 + s] == fx) p.p[FX_ORDER1 + s] = (float)cur;
    p.p[FX_ORDER1 + slot] = (float)fx;
}

void Ui::adjust(const Ctrl& c, float steps, bool fine) {
    lock();
    switch (c.type) {
        case C_KNOB: case C_ENUM: case C_OCTAVE: case C_TOGGLE: {
            Patch& p = P(c.a);
            float v = p.p[c.a] + steps * paramStep(c.a, fine);
            if (c.type == C_ENUM || c.type == C_TOGGLE) {   // enums wrap around
                int n = (int)kParams[c.a].max + 1;
                int iv = ((int)std::lround(p.p[c.a] + steps) % n + n) % n;
                v = (float)iv;
            }
            p.p[c.a] = clampParam(c.a, v);
            break;
        }
        case C_RADIO: break;
        case C_SLIDER:
            T().sliders[c.a][c.b] = dsp::clampf(T().sliders[c.a][c.b] + steps * (fine ? 0.005f : 0.04f), 0.f, 1.f);
            break;
        case C_MODSRC: { int s = T().mod[c.a].src + (int)steps; T().mod[c.a].src = (uint8_t)((s % S_COUNT + S_COUNT) % S_COUNT); break; }
        case C_MODDST: {
            int d = T().mod[c.a].dst + (int)steps;
            T().mod[c.a].dst = (uint8_t)((d % D_COUNT + D_COUNT) % D_COUNT);
            break;
        }
        case C_MODAMT: T().mod[c.a].amount = dsp::clampf(T().mod[c.a].amount + steps * (fine ? 0.002f : 0.02f), -1.f, 1.f); break;
        case C_MORPH: synth->morph = dsp::clampf(synth->morph + steps * (fine ? 0.002f : 0.02f), 0.f, 1.f); break;
        case C_TARGET: target ^= 1; break;
        case C_FXFROM: synth->fxFrom ^= 1; break;
        case C_MPE: synth->mpe = !synth->mpe; break;
        case C_USB:
            usbHost ^= 1;
            setUsbPortHost(usbHost != 0);
            toast(usbHost ? "USB: KEYBOARD/OSMOSE (NO CHARGING)" : "USB: COMPUTER");
            break;
        case C_SKIN: skin = ((skin + (int)steps) % kNumSkins + kNumSkins) % kNumSkins; break;
        case C_SCALE: scale = ((scale + (int)steps) % kNumScales + kNumScales) % kNumScales; break;
        case C_ROOT: root = ((root + (int)steps) % 12 + 12) % 12; break;
        case C_SAVESLOT: saveSlot = ((saveSlot + (int)steps) % kNumUser + kNumUser) % kNumUser; break;
        case C_FXSLOT: {
            int cur = (int)P(FX_ORDER1).p[FX_ORDER1 + c.a];
            setFxSlot(c.a, ((cur + (int)steps) % kNumFx + kNumFx) % kNumFx);
            break;
        }
        case C_NAME: {
            if (!grabbed) break;
            char* nm = T().name;
            int len = (int)std::strlen(nm);
            while (len <= nameCursor && len < (int)sizeof(T().name) - 1) nm[len++] = ' ', nm[len] = 0;
            const char* pos = std::strchr(kNameChars, nm[nameCursor]);
            int idx = pos ? (int)(pos - kNameChars) : 0;
            int n = (int)sizeof(kNameChars) - 1;
            idx = ((idx + (int)steps) % n + n) % n;
            nm[nameCursor] = kNameChars[idx];
            break;
        }
        default: break;
    }
    unlock();
}

void Ui::adjustCont(const Ctrl& c, float amount) {
    if (amount == 0.f) return;
    bool continuous = (c.type == C_KNOB && kParams[c.a].kind == K_CONT) || c.type == C_SLIDER ||
                      c.type == C_MODAMT || c.type == C_MORPH;
    if (continuous) {
        lock();
        if (c.type == C_KNOB) {
            const ParamInfo& pi = kParams[c.a];
            P(c.a).p[c.a] = clampParam(c.a, P(c.a).p[c.a] + amount * (pi.max - pi.min));
        } else if (c.type == C_SLIDER) {
            T().sliders[c.a][c.b] = dsp::clampf(T().sliders[c.a][c.b] + amount, 0.f, 1.f);
        } else if (c.type == C_MODAMT) {
            T().mod[c.a].amount = dsp::clampf(T().mod[c.a].amount + amount * 2.f, -1.f, 1.f);
        } else {
            synth->morph = dsp::clampf(synth->morph + amount, 0.f, 1.f);
        }
        unlock();
        return;
    }
    if (c.type == C_RADIO || c.type == C_BUTTON || c.type == C_PRESET || c.type == C_NAME) return;
    float k = 8.f;
    if (c.type == C_KNOB || c.type == C_ENUM || c.type == C_OCTAVE) k = std::max(4.f, kParams[c.a].max - kParams[c.a].min);
    else if (c.type == C_MODDST) k = 40.f;
    contAccum += amount * k;
    while (contAccum >= 1.f) { adjust(c, 1, false); contAccum -= 1.f; }
    while (contAccum <= -1.f) { adjust(c, -1, false); contAccum += 1.f; }
}

void Ui::resetCtrl(const Ctrl& c) {
    switch (c.type) {
        case C_KNOB: case C_ENUM: case C_OCTAVE: lock(); P(c.a).p[c.a] = kParams[c.a].def; unlock(); break;
        case C_SLIDER: doAction(c.a ? A_SHAPE_B : A_SHAPE_A); break;
        case C_MODSRC: case C_MODDST: case C_MODAMT: lock(); T().mod[c.a] = ModSlot{}; unlock(); toast("SLOT CLEARED"); break;
        case C_MORPH: lock(); synth->morph = 0.5f; unlock(); break;
        case C_FXSLOT: {   // Y on a chain slot toggles that effect's bypass
            static const int onParam[kNumFx] = {PRE_ON, FLG_ON, CHO_ON, DLY_ON, REV_ON};
            int id = (int)P(FX_ORDER1).p[FX_ORDER1 + c.a];
            lock(); float& v = P(onParam[id]).p[onParam[id]]; v = v > 0.5f ? 0.f : 1.f; unlock();
            toast(std::string(kFxNames[id]) + (v > 0.5f ? " ON" : " BYPASSED"));
            break;
        }
        case C_PRESET:
            if (c.a < kNumFactory) { toast("FACTORY PRESETS ARE READ-ONLY"); break; }
            if (confirmIdx == c.a && confirmT > 0.f) { saveToSlot(c.a - kNumFactory); confirmIdx = -1; }
            else { confirmIdx = c.a; confirmT = 2.f; toast("PRESS Y AGAIN TO SAVE HERE"); }
            break;
        default: break;
    }
}

void Ui::loadPreset(int idx, int slot) {
    if (idx < 0 || idx >= kNumPresets) return;
    if (bank->isEmpty[idx]) { toast("EMPTY SLOT"); return; }
    lock();
    (slot ? synth->patchB : synth->patchA) = bank->patches[idx];
    unlock();
    (slot ? presetB : presetA) = idx;
    toast(std::string(slot ? "B < " : "A < ") + bank->patches[idx].name);
}

void Ui::saveToSlot(int slot) {
    Patch copy = T();
    // trailing spaces from the name editor are trimmed
    for (int i = (int)std::strlen(copy.name) - 1; i >= 0 && copy.name[i] == ' '; i--) copy.name[i] = 0;
    if (!copy.name[0] || PresetBank::isFactoryName(copy.name))
        std::snprintf(copy.name, sizeof copy.name, "USER %02d", slot + 1);
    if (bank->saveUser(slot, copy)) {
        lock(); std::memcpy(T().name, copy.name, sizeof copy.name); unlock();
        (target ? presetB : presetA) = kNumFactory + slot;
        saveSlot = slot;
        toast(std::string("SAVED ") + copy.name);
    } else toast("SAVE FAILED");
}

void Ui::doAction(int a) {
    switch (a) {
        case A_SAVE: saveToSlot(saveSlot); break;
        case A_CLEAR_SLOT:
            if (confirmIdx == -2 && confirmT > 0.f) { bank->clearUser(saveSlot); confirmIdx = -1; toast("SLOT CLEARED"); }
            else { confirmIdx = -2; confirmT = 2.f; toast("PRESS AGAIN TO CLEAR THE SLOT"); }
            break;
        case A_INIT: lock(); T().init(); unlock(); toast("INIT"); break;
        case A_COPY_AB: lock(); synth->patchB = synth->patchA; unlock(); presetB = presetA; toast("COPIED A > B"); break;
        case A_COPY_BA: lock(); synth->patchA = synth->patchB; unlock(); presetA = presetB; toast("COPIED B > A"); break;
        case A_SWAP: lock(); std::swap(synth->patchA, synth->patchB); unlock(); std::swap(presetA, presetB); toast("SWAPPED"); break;
        case A_RANDOM: {
            auto rnd = [] { return (float)std::rand() / (float)RAND_MAX; };
            lock();
            Patch& p = T();
            p.p[OSC_A_STEPS] = (float)(3 + std::rand() % 22);
            p.p[OSC_B_STEPS] = (float)(2 + std::rand() % 16);
            p.p[OSC_A_OCT] = (float)(std::rand() % 3 - 1);
            p.p[OSC_B_OCT] = (float)(std::rand() % 4 - 1);
            p.p[OSC_A_GLIDE] = rnd() < 0.5f ? 0.f : rnd();
            p.p[OSC_B_GLIDE] = rnd() < 0.5f ? 0.f : rnd();
            p.p[OSC_MIX] = rnd();
            p.p[OSC_B_DETUNE] = rnd() < 0.5f ? 0.f : (rnd() - 0.5f) * 30.f;
            p.p[OSC_XMOD] = rnd() < 0.7f ? 0.f : rnd() * 0.5f;
            p.p[FLT_TYPE] = (float)(std::rand() % 4);
            p.p[FLT_RESP] = (float)(std::rand() % 2);
            p.p[FLT_CUTOFF] = 0.35f + rnd() * 0.55f;
            p.p[FLT_RES] = rnd() * 0.7f;
            p.p[FLT_ENV] = (rnd() - 0.3f) * 0.8f;
            p.p[FLT_SLOPE] = 2.f + rnd() * 2.f;
            p.p[ENV1_A] = rnd() * 0.6f;
            p.p[ENV1_D] = 0.3f + rnd() * 0.4f;
            p.p[ENV1_S] = rnd();
            p.p[ENV1_R] = 0.3f + rnd() * 0.4f;
            for (int k = 0; k < 4; k++) {
                p.p[LFO1_RATE + k * kLfoStride] = rnd() * 0.6f;
                p.p[LFO1_SHAPE + k * kLfoStride] = rnd() * 5.f;
            }
            for (int b = 0; b < 2; b++) applyShape(p, b, std::rand() % SH_COUNT, (unsigned)std::rand());
            const int srcs[] = {S_LFO1, S_LFO2, S_LFO3, S_LFO4, S_ENV3, S_SH, S_RANDOM};
            for (int s = 5; s < 9; s++) {
                int d = rnd() < 0.5f ? D_A_TILT + std::rand() % 8 : D_A_SLIDER0 + std::rand() % 10;
                p.mod[s] = {(uint8_t)srcs[std::rand() % 7], (uint8_t)d, (rnd() - 0.5f) * 0.8f};
            }
            std::snprintf(p.name, sizeof p.name, "RANDOM");
            unlock();
            toast("RANDOMIZED");
            break;
        }
        case A_SHAPE_A: case A_SHAPE_B: {
            int b = a == A_SHAPE_B;
            shapeIdx[b] = (shapeIdx[b] + 1) % SH_COUNT;
            lock(); applyShape(T(), b, shapeIdx[b], (unsigned)std::rand()); unlock();
            toast(std::string("BANK ") + (b ? "B: " : "A: ") + kShapeNames[shapeIdx[b]]);
            break;
        }
    }
}

void Ui::activate(const Ctrl& c) {
    switch (c.type) {
        case C_BUTTON: doAction(c.a); break;
        case C_PRESET: loadPreset(c.a, 0); break;
        case C_RADIO: lock(); P(c.a).p[c.a] = (float)c.b; unlock(); break;
        case C_TOGGLE: case C_TARGET: case C_FXFROM: case C_MPE: case C_USB: case C_SKIN: adjust(c, 1, false); break;
        case C_NAME: grabbed = !grabbed; if (grabbed) nameCursor = 0; break;
        default: grabbed = !grabbed; break;
    }
}

// ======================================================================
// navigation and input
// ======================================================================

void Ui::navigate(int dir) {
    Ctrl* f = focused();
    if (!f) return;
    int cx = f->cx(), cy = f->cy();
    int best = -1;
    float bestScore = 1e9f;
    for (int i = 0; i < (int)ctrls.size(); i++) {
        if (i == focus[page]) continue;
        const Ctrl& c = ctrls[i];
        float dx = (float)(c.cx() - cx), dy = (float)(c.cy() - cy);
        float along, across;
        switch (dir) {
            case B_RIGHT: along = dx; across = std::fabs(dy); break;
            case B_LEFT: along = -dx; across = std::fabs(dy); break;
            case B_DOWN: along = dy; across = std::fabs(dx); break;
            default: along = -dy; across = std::fabs(dx); break;
        }
        if (along <= 4.f) continue;
        float score = along + across * 2.5f;
        if (score < bestScore) { bestScore = score; best = i; }
    }
    if (best >= 0) { focus[page] = best; contAccum = 0.f; }
}

void Ui::noteOn(int n, float v) { lock(); synth->noteOn(n, v, 0); unlock(); }
void Ui::noteOff(int n) { lock(); synth->noteOff(n, 0); unlock(); }

void Ui::releaseAllKeys() {
    for (auto& v : btnNotes) { for (int n : v) noteOff(n); v.clear(); }
    for (int n : latched) noteOff(n);
    latched.clear();
}

void Ui::keysPress(Btn b, bool down) {
    int deg = -1;
    switch (b) {
        case B_LEFT: deg = 0; break; case B_DOWN: deg = 1; break; case B_RIGHT: deg = 2; break; case B_UP: deg = 3; break;
        case B_Y: deg = 4; break; case B_B: deg = 5; break; case B_A: deg = 6; break; case B_X: deg = 7; break;
        default: return;
    }
    if (!down) {
        if (!latch) for (int n : btnNotes[b]) noteOff(n);
        btnNotes[b].clear();
        return;
    }
    const ScaleDef& sc = kScales[scale];
    auto degNote = [&](int d) { return 12 * (keysOct + 1) + root + sc.steps[d % sc.n] + 12 * (d / sc.n); };
    std::vector<int> notes;
    notes.push_back(degNote(deg));
    if (chordMode) { notes.push_back(degNote(deg + 2)); notes.push_back(degNote(deg + 4)); }
    if (latch) {
        for (int n : latched) noteOff(n);
        latched = notes;
    }
    for (int n : notes) noteOn(n, 0.8f);
    btnNotes[b] = notes;
}

void Ui::handlePress(Btn b) {
    Ctrl* c = focused();
    switch (b) {
        case B_UP: case B_DOWN: case B_LEFT: case B_RIGHT: {
            if (grabbed && c) {
                bool horiz = b == B_LEFT || b == B_RIGHT;
                if (c->type == C_SLIDER && horiz) {
                    // draw mode: move to the neighbouring slider, keep the grab
                    int want = c->b + (b == B_RIGHT ? 1 : -1);
                    for (int i = 0; i < (int)ctrls.size(); i++)
                        if (ctrls[i].type == C_SLIDER && ctrls[i].a == c->a && ctrls[i].b == want) { focus[page] = i; break; }
                    break;
                }
                if (c->type == C_NAME && horiz) {
                    nameCursor = std::max(0, std::min((int)sizeof(T().name) - 2, nameCursor + (b == B_RIGHT ? 1 : -1)));
                    break;
                }
                float dir = (b == B_UP || b == B_RIGHT) ? 1.f : -1.f;
                adjust(*c, dir, horiz && c->type != C_ENUM && c->type != C_FXSLOT);
            } else {
                navigate(b);
            }
            break;
        }
        case B_A: if (c) activate(*c); break;
        case B_B: grabbed = false; break;
        case B_X:
            if (c && c->type == C_PRESET) loadPreset(c->a, 1);
            else if (auditionNote < 0) { auditionNote = 12 * (keysOct + 1) + root; noteOn(auditionNote, 0.8f); }
            break;
        case B_Y: if (c) resetCtrl(*c); break;
        default: break;
    }
}

void Ui::button(Btn b, bool down) {
    if (b < 0 || b >= B_COUNT) return;
    bool was = held[b];
    held[b] = down;
    if (down && was) return;   // ignore key-repeat duplicates
    if (!down && !was) return;

    if (down) {
        switch (b) {
            case B_MENU:
                if (menuPresses > 0 && menuT > 0.f) { quitRequested = true; return; }
                menuPresses = 1; menuT = 2.f; toast("PRESS MENU AGAIN TO QUIT");
                return;
            case B_SELECT:
                if (held[B_START]) { lock(); synth->panic(); unlock(); releaseAllKeys(); toast("PANIC: ALL NOTES OFF"); return; }
                releaseAllKeys();
                keysMode = !keysMode; grabbed = false;
                lock(); synth->setJoy(0, 0); unlock();
                toast(keysMode ? "KEYS MODE" : "EDIT MODE");
                return;
            case B_START:
                if (held[B_SELECT]) { lock(); synth->panic(); unlock(); releaseAllKeys(); toast("PANIC: ALL NOTES OFF"); return; }
                target ^= 1;
                toast(target ? "EDITING PATCH B" : "EDITING PATCH A");
                return;
            case B_L3:
                lock(); synth->morph = synth->morphValue(); unlock();
                toast("CROSSFADER LATCHED");
                return;
            default: break;
        }
    }

    if (keysMode) {
        if (down) {
            switch (b) {
                case B_L1: keysOct = std::max(1, keysOct - 1); toast("OCTAVE " + std::to_string(keysOct)); return;
                case B_R1: keysOct = std::min(7, keysOct + 1); toast("OCTAVE " + std::to_string(keysOct)); return;
                case B_L2: latch = !latch; if (!latch) releaseAllKeys(); toast(latch ? "LATCH ON" : "LATCH OFF"); return;
                case B_R2: chordMode = !chordMode; toast(chordMode ? "CHORDS ON" : "CHORDS OFF"); return;
                default: break;
            }
        }
        keysPress(b, down);
        return;
    }

    if (!down) {
        if (b == B_X && auditionNote >= 0) { noteOff(auditionNote); auditionNote = -1; }
        return;
    }
    switch (b) {
        case B_L1: page = (page + NUM_PAGES - 1) % NUM_PAGES; grabbed = false; return;
        case B_R1: page = (page + 1) % NUM_PAGES; grabbed = false; return;
        case B_L2: case B_R2: {
            int& cur = target ? presetB : presetA;
            int idx = cur;
            for (int tries = 0; tries < kNumPresets; tries++) {   // skip empty user slots
                idx = ((idx + (b == B_R2 ? 1 : -1)) % kNumPresets + kNumPresets) % kNumPresets;
                if (!bank->isEmpty[idx]) break;
            }
            loadPreset(idx, target);
            return;
        }
        default: break;
    }
    repeatT[b] = 0.38f;
    handlePress(b);
}

void Ui::axes(float lx_, float ly_, float rx_, float ry_) { lx = lx_; ly = ly_; rx = rx_; ry = ry_; }

void Ui::mouseDown(int x, int y) {
    mouseHeld = true;
    mouseLastY = y;
    if (y < 28 && x >= 150 && x < 150 + NUM_PAGES * 96) { page = (x - 150) / 96; grabbed = false; return; }
    for (int i = 0; i < (int)ctrls.size(); i++) {
        const Ctrl& c = ctrls[i];
        if (x >= c.x && x < c.x + c.w && y >= c.y && y < c.y + c.h) {
            focus[page] = i;
            switch (c.type) {
                case C_BUTTON: case C_PRESET: case C_RADIO: case C_TOGGLE: case C_TARGET: case C_FXFROM:
                case C_MPE: case C_USB: case C_SKIN: activate(c); break;
                case C_ENUM: case C_MODSRC: case C_MODDST: case C_SCALE: case C_ROOT: case C_SAVESLOT:
                case C_FXSLOT: adjust(c, 1, false); break;
                default: break;
            }
            mouseMove(x, y);
            return;
        }
    }
}

void Ui::mouseUp() { mouseHeld = false; }

void Ui::mouseMove(int x, int y) {
    if (!mouseHeld) return;
    Ctrl* c = focused();
    if (!c) return;
    if (c->type == C_SLIDER) {
        for (int i = 0; i < (int)ctrls.size(); i++) {
            const Ctrl& s = ctrls[i];
            if (s.type == C_SLIDER && s.a == c->a && x >= s.x && x < s.x + s.w) { focus[page] = i; c = &ctrls[i]; break; }
        }
        int top = c->y + 14, bot = c->y + c->h - 30;
        float v = dsp::clampf((float)(bot - y) / (bot - top), 0.f, 1.f);
        lock(); T().sliders[c->a][c->b] = v; unlock();
    } else if (c->type == C_OCTAVE) {
        int top = c->y + 18, bot = c->y + c->h - 18;
        float v = dsp::clampf((float)(bot - y) / (bot - top), 0.f, 1.f);
        lock(); P(c->a).p[c->a] = clampParam(c->a, -3.f + v * 6.f); unlock();
    } else if (c->type == C_MORPH) {
        lock(); synth->morph = dsp::clampf((float)(x - c->x - 30) / (c->w - 60), 0.f, 1.f); unlock();
    } else if (c->type == C_KNOB || c->type == C_MODAMT) {
        adjustCont(*c, (mouseLastY - y) * 0.005f);
    }
    mouseLastY = y;
}

void Ui::wheel(int dy) {
    Ctrl* c = focused();
    if (c) adjust(*c, (float)dy, true);
}

void Ui::update(float dt) {
    time += dt;
    if (toastT > 0.f) toastT -= dt;
    if (confirmT > 0.f) confirmT -= dt;
    if (menuT > 0.f) { menuT -= dt; if (menuT <= 0.f) menuPresses = 0; }
    if (builtSkin != skin) buildSkin();
    build();
    shHist[shHistPos] = synth->mon.shVal;
    shHistPos = (shHistPos + 1) & 255;

    // sticks: left X = crossfader offset, left Y = "mod wheel"; right stick edits or modulates
    float mx = dead(lx), my = dead(ly), jx = dead(rx), jy = dead(ry);
    lock();
    synth->morphOffset = mx * 0.5f;
    if (my != 0.f) synth->setModWheel(-my);
    if (keysMode) synth->setJoy(jx, -jy);
    unlock();
    if (!keysMode) {
        Ctrl* c = focused();
        if (c) {
            float vy = -jy, vx = jx;
            if (vy != 0.f) adjustCont(*c, vy * std::fabs(vy) * dt * 0.7f);
            if (vx != 0.f) adjustCont(*c, vx * std::fabs(vx) * dt * 0.08f);
        }
        const Btn rep[] = {B_UP, B_DOWN, B_LEFT, B_RIGHT};
        for (Btn b : rep) {
            if (!held[b]) continue;
            repeatT[b] -= dt;
            if (repeatT[b] <= 0.f) { repeatT[b] = 0.06f; handlePress(b); }
        }
    }
}
