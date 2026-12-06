// Parameter table, patch structure, modulation matrix definitions and preset morphing.
#pragma once
#include <cstdint>
#include <string>

constexpr int kMaxSteps = 32;      // max sliders per bank
constexpr int kNumVoices = 8;
constexpr int kNumModSlots = 16;
constexpr int kNumLfos = 8;
constexpr int kNumFx = 5;

enum ParamKind { K_CONT, K_INT, K_ENUM };

enum Unit {
    U_PCT, U_BIP, U_OCT, U_INT, U_SEMI, U_CENTS, U_PHASE, U_CUTOFF, U_GAIN, U_POLES,
    U_ENVT, U_LFOHZ, U_SHAPE, U_GLIDE, U_PAN, U_DLYMS, U_PREDLY, U_DECAY,
    U_BASSX, U_ENUM, U_FLGSPD, U_FLGMS, U_UNIDET
};

// One LFO's five parameters. LFO k's parameters start at LFO1_RATE + k * kLfoStride.
#define DEK8_LFO(X, n, rate, shape, mode) \
    X(LFO##n##_RATE,  "l" #n "_rate",  "RATE",  0, 1, rate,  K_CONT, U_LFOHZ, nullptr) \
    X(LFO##n##_SHAPE, "l" #n "_shape", "SHAPE", 0, 5, shape, K_CONT, U_SHAPE, nullptr) \
    X(LFO##n##_PW,    "l" #n "_pw",    "PW",    0.02f, 0.98f, 0.5f, K_CONT, U_PCT, nullptr) \
    X(LFO##n##_STEP,  "l" #n "_step",  "OUTPUT", 0, 1, 0,     K_ENUM, U_ENUM, kLfoStepNames) \
    X(LFO##n##_MODE,  "l" #n "_mode",  "MODE",  0, 2, mode,  K_ENUM, U_ENUM, kLfoModeNames)

// X(ID, key, label, min, max, default, kind, unit, enumList)
#define DEK8_PARAMS(X) \
    X(OSC_A_OCT,   "a_oct",   "OCTAVE A",  -3, 3, 0,    K_INT,  U_OCT, nullptr) \
    X(OSC_B_OCT,   "b_oct",   "OCTAVE B",  -3, 3, -1,   K_INT,  U_OCT, nullptr) \
    X(OSC_A_STEPS, "a_steps", "SLIDERS A",  2, 32, 10,  K_INT,  U_INT, nullptr) \
    X(OSC_B_STEPS, "b_steps", "SLIDERS B",  2, 32, 10,  K_INT,  U_INT, nullptr) \
    X(OSC_A_GLIDE, "a_smooth","SMOOTH A",   0, 1, 0,    K_CONT, U_PCT, nullptr) \
    X(OSC_B_GLIDE, "b_smooth","SMOOTH B",   0, 1, 0,    K_CONT, U_PCT, nullptr) \
    X(OSC_MIX,     "mix",     "MIX A/B",    0, 1, 0.5f, K_CONT, U_PCT, nullptr) \
    X(OSC_LEVEL,   "level",   "OSC LEVEL",  0, 1, 0.8f, K_CONT, U_PCT, nullptr) \
    X(OSC_TUNE,    "tune",    "COARSE",   -24, 24, 0,   K_INT,  U_SEMI, nullptr) \
    X(OSC_FINE,    "fine",    "FINE",    -100, 100, 0,  K_CONT, U_CENTS, nullptr) \
    X(OSC_B_DETUNE,"b_detune","DETUNE B",-100, 100, 0,  K_CONT, U_CENTS, nullptr) \
    X(OSC_B_PHASE, "b_phase", "PHASE B",    0, 1, 0,    K_CONT, U_PHASE, nullptr) \
    X(OSC_XMOD,    "xmod",    "B>CORE FM",  0, 1, 0,    K_CONT, U_PCT, nullptr) \
    X(OSC_NOISE,   "noise",   "NOISE",      0, 1, 0,    K_CONT, U_PCT, nullptr) \
    X(NOISE_COLOR, "ncolor",  "NOISE TONE", 0, 1, 0,    K_CONT, U_PCT, nullptr) \
    X(FLT_TYPE,    "ftype",   "FILTER",     0, 3, 0,    K_ENUM, U_ENUM, kFilterNames) \
    X(FLT_RESP,    "fresp",   "RESPONSE",   0, 1, 0,    K_ENUM, U_ENUM, kRespNames) \
    X(FLT_CUTOFF,  "cutoff",  "CUTOFF",     0, 1, 0.7f, K_CONT, U_CUTOFF, nullptr) \
    X(FLT_RES,     "res",     "RESONANCE",  0, 1, 0.2f, K_CONT, U_PCT, nullptr) \
    X(FLT_DRIVE,   "drive",   "DRIVE",      0, 2, 1.0f, K_CONT, U_GAIN, nullptr) \
    X(FLT_SLOPE,   "slope",   "440 POLES",  2, 4, 4,    K_CONT, U_POLES, nullptr) \
    X(FLT_KEYTRK,  "keytrk",  "KEY TRACK",  0, 1, 0.5f, K_CONT, U_PCT, nullptr) \
    X(FLT_ENV,     "fenv",    "ENV2 AMT",  -1, 1, 0.3f, K_CONT, U_BIP, nullptr) \
    X(FLT_VEL,     "fvel",    "VEL>CUT",    0, 1, 0.2f, K_CONT, U_PCT, nullptr) \
    X(ENV1_A,      "e1_a",    "ATTACK",     0, 1, 0.05f,K_CONT, U_ENVT, nullptr) \
    X(ENV1_D,      "e1_d",    "DECAY",      0, 1, 0.45f,K_CONT, U_ENVT, nullptr) \
    X(ENV1_S,      "e1_s",    "SUSTAIN",    0, 1, 0.7f, K_CONT, U_PCT, nullptr) \
    X(ENV1_R,      "e1_r",    "RELEASE",    0, 1, 0.4f, K_CONT, U_ENVT, nullptr) \
    X(AMP_VEL,     "ampvel",  "VEL>AMP",    0, 1, 0.5f, K_CONT, U_PCT, nullptr) \
    X(ENV2_A,      "e2_a",    "ATTACK",     0, 1, 0.0f, K_CONT, U_ENVT, nullptr) \
    X(ENV2_D,      "e2_d",    "DECAY",      0, 1, 0.45f,K_CONT, U_ENVT, nullptr) \
    X(ENV2_S,      "e2_s",    "SUSTAIN",    0, 1, 0.3f, K_CONT, U_PCT, nullptr) \
    X(ENV2_R,      "e2_r",    "RELEASE",    0, 1, 0.4f, K_CONT, U_ENVT, nullptr) \
    X(ENV3_A,      "e3_a",    "ATTACK",     0, 1, 0.3f, K_CONT, U_ENVT, nullptr) \
    X(ENV3_D,      "e3_d",    "DECAY",      0, 1, 0.5f, K_CONT, U_ENVT, nullptr) \
    X(ENV3_S,      "e3_s",    "SUSTAIN",    0, 1, 0.5f, K_CONT, U_PCT, nullptr) \
    X(ENV3_R,      "e3_r",    "RELEASE",    0, 1, 0.5f, K_CONT, U_ENVT, nullptr) \
    DEK8_LFO(X, 1, 0.42f, 0, 0) \
    DEK8_LFO(X, 2, 0.30f, 1, 1) \
    DEK8_LFO(X, 3, 0.36f, 2, 0) \
    DEK8_LFO(X, 4, 0.50f, 3, 0) \
    DEK8_LFO(X, 5, 0.25f, 4, 1) \
    DEK8_LFO(X, 6, 0.55f, 5, 0) \
    DEK8_LFO(X, 7, 0.20f, 0, 2) \
    DEK8_LFO(X, 8, 0.70f, 1, 0) \
    X(SH_INPUT,    "sh_in",   "INPUT",      0, 12, 8,   K_ENUM, U_ENUM, kShInputNames) \
    X(SH_RATE,     "sh_rate", "RATE",       0, 1, 0.5f, K_CONT, U_LFOHZ, nullptr) \
    X(SH_SYNC,     "sh_sync", "CLOCK",      0, 10, 0,   K_ENUM, U_ENUM, kShSyncNames) \
    X(SH_DIV,      "sh_div",  "DIVISION",   0, 8, 3,    K_ENUM, U_ENUM, kShDivNames) \
    X(SH_GLIDE,    "sh_glide","SLEW",       0, 1, 0,    K_CONT, U_PCT, nullptr) \
    X(VOICE_MODE,  "vmode",   "VOICE MODE", 0, 2, 0,    K_ENUM, U_ENUM, kVoiceModeNames) \
    X(UNISON,      "unison",  "UNISON",     1, 8, 1,    K_INT,  U_INT, nullptr) \
    X(UNI_DETUNE,  "udetune", "DETUNE",     0, 1, 0.2f, K_CONT, U_UNIDET, nullptr) \
    X(UNI_SPREAD,  "uspread", "SPREAD",     0, 1, 0.6f, K_CONT, U_PCT, nullptr) \
    X(GLIDE,       "glide",   "GLIDE",      0, 1, 0,    K_CONT, U_GLIDE, nullptr) \
    X(DRIFT,       "drift",   "DRIFT",      0, 1, 0.15f,K_CONT, U_PCT, nullptr) \
    X(BEND_RANGE,  "bend",    "BEND RANGE", 0, 24, 2,   K_INT,  U_SEMI, nullptr) \
    X(MPE_RANGE,   "mpebend", "MPE BEND",   0, 96, 48,  K_INT,  U_SEMI, nullptr) \
    X(PAN_ON,      "pan_on",  "VOICE PAN",  0, 1, 1,    K_ENUM, U_ENUM, kOffOnNames) \
    X(PAN1,        "pan1",    "PAN 1",  -0.7f, 0.7f, -0.7f, K_CONT, U_PAN, nullptr) \
    X(PAN2,        "pan2",    "PAN 2",  -0.7f, 0.7f, 0.7f,  K_CONT, U_PAN, nullptr) \
    X(PAN3,        "pan3",    "PAN 3",  -0.7f, 0.7f, -0.5f, K_CONT, U_PAN, nullptr) \
    X(PAN4,        "pan4",    "PAN 4",  -0.7f, 0.7f, 0.5f,  K_CONT, U_PAN, nullptr) \
    X(PAN5,        "pan5",    "PAN 5",  -0.7f, 0.7f, -0.3f, K_CONT, U_PAN, nullptr) \
    X(PAN6,        "pan6",    "PAN 6",  -0.7f, 0.7f, 0.3f,  K_CONT, U_PAN, nullptr) \
    X(PAN7,        "pan7",    "PAN 7",  -0.7f, 0.7f, -0.1f, K_CONT, U_PAN, nullptr) \
    X(PAN8,        "pan8",    "PAN 8",  -0.7f, 0.7f, 0.1f,  K_CONT, U_PAN, nullptr) \
    X(MASTER,      "master",  "VOLUME",     0, 1, 0.7f, K_CONT, U_PCT, nullptr) \
    X(FX_ORDER1,   "fx1",     "SLOT 1",     0, 4, 0,    K_ENUM, U_ENUM, kFxNames) \
    X(FX_ORDER2,   "fx2",     "SLOT 2",     0, 4, 1,    K_ENUM, U_ENUM, kFxNames) \
    X(FX_ORDER3,   "fx3",     "SLOT 3",     0, 4, 2,    K_ENUM, U_ENUM, kFxNames) \
    X(FX_ORDER4,   "fx4",     "SLOT 4",     0, 4, 3,    K_ENUM, U_ENUM, kFxNames) \
    X(FX_ORDER5,   "fx5",     "SLOT 5",     0, 4, 4,    K_ENUM, U_ENUM, kFxNames) \
    X(PRE_ON,      "pre_on",  "PREAMP",     0, 1, 0,    K_ENUM, U_ENUM, kBypassNames) \
    X(PRE_DRIVE,   "pre_drv", "AMOUNT",     0, 1, 0.3f, K_CONT, U_PCT, nullptr) \
    X(PRE_CHAR,    "pre_chr", "CHARACTER",  0, 1, 0.3f, K_CONT, U_PCT, nullptr) \
    X(PRE_TONE,    "pre_tone","TONE",       0, 1, 0.5f, K_CONT, U_PCT, nullptr) \
    X(PRE_LEVEL,   "pre_lvl", "OUTPUT",     0, 1, 0.5f, K_CONT, U_PCT, nullptr) \
    X(FLG_ON,      "flg_on",  "FLANGER",    0, 1, 0,    K_ENUM, U_ENUM, kBypassNames) \
    X(FLG_SPEED,   "flg_spd", "SPEED",      0, 1, 0.3f, K_CONT, U_FLGSPD, nullptr) \
    X(FLG_WIDTH,   "flg_wid", "WIDTH",      0, 1, 0.6f, K_CONT, U_PCT, nullptr) \
    X(FLG_REGEN,   "flg_reg", "REGEN",      0, 1, 0.5f, K_CONT, U_PCT, nullptr) \
    X(FLG_DTIME,   "flg_dt",  "D-TIME",     0, 1, 0.3f, K_CONT, U_FLGMS, nullptr) \
    X(FLG_STARVE,  "flg_bat", "STARVE",     0, 1, 0,    K_CONT, U_PCT, nullptr) \
    X(FLG_STEREO,  "flg_st",  "STEREO",     0, 1, 0.5f, K_CONT, U_PCT, nullptr) \
    X(FLG_MIX,     "flg_mix", "MIX",        0, 1, 0.5f, K_CONT, U_PCT, nullptr) \
    X(CHO_ON,      "cho_on",  "CHORUS",     0, 1, 0,    K_ENUM, U_ENUM, kBypassNames) \
    X(CHO_MODE,    "cho_mode","MODE",       0, 2, 0,    K_ENUM, U_ENUM, kChorusNames) \
    X(CHO_HISS,    "cho_hiss","BBD HISS",   0, 1, 0.2f, K_CONT, U_PCT, nullptr) \
    X(CHO_MIX,     "cho_mix", "MIX",        0, 1, 0.5f, K_CONT, U_PCT, nullptr) \
    X(DLY_ON,      "dly_on",  "DELAY",      0, 1, 0,    K_ENUM, U_ENUM, kBypassNames) \
    X(DLY_MODE,    "d_mode",  "MODE",       0, 2, 0,    K_ENUM, U_ENUM, kDelayModeNames) \
    X(DLY_TIME_L,  "d_timel", "TIME L",     0, 1, 0.5f, K_CONT, U_DLYMS, nullptr) \
    X(DLY_TIME_R,  "d_timer", "TIME R",     0, 1, 0.55f,K_CONT, U_DLYMS, nullptr) \
    X(DLY_FDBK,    "d_fdbk",  "FEEDBACK",   0, 1.05f, 0.35f, K_CONT, U_PCT, nullptr) \
    X(DLY_WOW,     "d_wow",   "WOW/FLUT",   0, 1, 0.2f, K_CONT, U_PCT, nullptr) \
    X(DLY_AGE,     "d_age",   "AGE",        0, 1, 0.3f, K_CONT, U_PCT, nullptr) \
    X(DLY_LOWCUT,  "d_locut", "LOW CUT",    0, 1, 0.1f, K_CONT, U_CUTOFF, nullptr) \
    X(DLY_HICUT,   "d_hicut", "HIGH CUT",   0, 1, 0.8f, K_CONT, U_CUTOFF, nullptr) \
    X(DLY_PING,    "d_ping",  "PING-PONG",  0, 1, 0.5f, K_CONT, U_PCT, nullptr) \
    X(DLY_DIFF,    "d_diff",  "DIFFUSION",  0, 1, 0,    K_CONT, U_PCT, nullptr) \
    X(DLY_MIX,     "d_mix",   "MIX",        0, 1, 0.25f,K_CONT, U_PCT, nullptr) \
    X(REV_ON,      "rev_on",  "REVERB",     0, 1, 1,    K_ENUM, U_ENUM, kBypassNames) \
    X(REV_MODE,    "r_mode",  "MODE",       0, 6, 0,    K_ENUM, U_ENUM, kReverbModeNames) \
    X(REV_COLOR,   "r_color", "COLOR",      0, 2, 2,    K_ENUM, U_ENUM, kReverbColorNames) \
    X(REV_PREDLY,  "r_pre",   "PREDELAY",   0, 1, 0.1f, K_CONT, U_PREDLY, nullptr) \
    X(REV_DECAY,   "r_decay", "DECAY",      0, 1, 0.5f, K_CONT, U_DECAY, nullptr) \
    X(REV_SIZE,    "r_size",  "SIZE",       0, 1, 0.6f, K_CONT, U_PCT, nullptr) \
    X(REV_ATTACK,  "r_att",   "ATTACK",     0, 1, 0.3f, K_CONT, U_PCT, nullptr) \
    X(REV_EDIFF,   "r_ediff", "EARLY DIF",  0, 1, 0.7f, K_CONT, U_PCT, nullptr) \
    X(REV_LDIFF,   "r_ldiff", "LATE DIF",   0, 1, 0.6f, K_CONT, U_PCT, nullptr) \
    X(REV_MODRATE, "r_mrate", "MOD RATE",   0, 1, 0.3f, K_CONT, U_PCT, nullptr) \
    X(REV_MODDEPTH,"r_mdepth","MOD DEPTH",  0, 1, 0.4f, K_CONT, U_PCT, nullptr) \
    X(REV_HICUT,   "r_hicut", "HIGH CUT",   0, 1, 0.75f,K_CONT, U_CUTOFF, nullptr) \
    X(REV_LOWCUT,  "r_locut", "LOW CUT",    0, 1, 0.05f,K_CONT, U_CUTOFF, nullptr) \
    X(REV_BASS,    "r_bass",  "BASS MULT",  0, 1, 0.5f, K_CONT, U_BASSX, nullptr) \
    X(REV_MIX,     "r_mix",   "MIX",        0, 1, 0.22f,K_CONT, U_PCT, nullptr)

extern const char* const kLfoModeNames[];
extern const char* const kLfoStepNames[];
extern const char* const kVoiceModeNames[];
extern const char* const kFilterNames[];
extern const char* const kRespNames[];
extern const char* const kShInputNames[];
extern const char* const kShSyncNames[];
extern const char* const kShDivNames[];
extern const char* const kOffOnNames[];
extern const char* const kBypassNames[];
extern const char* const kFxNames[];
extern const char* const kChorusNames[];
extern const char* const kDelayModeNames[];
extern const char* const kReverbModeNames[];
extern const char* const kReverbColorNames[];

enum ParamId {
#define X(id, key, label, mn, mx, def, kind, unit, en) id,
    DEK8_PARAMS(X)
#undef X
    NUM_PARAMS
};

constexpr int kLfoStride = LFO2_RATE - LFO1_RATE;
static_assert(kLfoStride == 5, "LFO parameter block must be 5 wide");
static_assert(LFO8_RATE == LFO1_RATE + 7 * kLfoStride, "LFO blocks must be contiguous");
// Effects settings are never morphed: the crossfader blends the voices before the effects.
constexpr int FX_FIRST = FX_ORDER1, FX_LAST = REV_MIX;

enum FxId { FX_PREAMP, FX_FLANGER, FX_CHORUS, FX_DELAY, FX_REVERB };
enum FilterType { FT_440, FT_480, FT_DELTA, FT_Q150 };

struct ParamInfo {
    const char* key;
    const char* label;
    float min, max, def;
    ParamKind kind;
    Unit unit;
    const char* const* enumNames;
};
extern const ParamInfo kParams[NUM_PARAMS];

// ---- Modulation matrix ----
enum ModSource {
    S_NONE,
    S_LFO1, S_LFO2, S_LFO3, S_LFO4, S_LFO5, S_LFO6, S_LFO7, S_LFO8,
    S_ENV1, S_ENV2, S_ENV3, S_SH, S_OSC_A, S_OSC_B, S_NOISE,
    S_VELOCITY, S_KEY, S_PRESSURE, S_SLIDE, S_NOTEBEND, S_MODWHEEL,
    S_JOY_X, S_JOY_Y, S_RANDOM, S_VOICE, S_UNISON,
    S_COUNT
};
extern const char* const kSourceNames[S_COUNT];
// Audio-rate sources: evaluated every sample when routed to an audio-rate destination.
inline bool isFastSource(int s) { return (s >= S_LFO1 && s <= S_LFO8) || s == S_SH || s == S_OSC_A || s == S_OSC_B || s == S_NOISE; }

enum ModDest {
    D_NONE,
    // audio-rate destinations (sample-accurate modulation)
    D_PITCH, D_MIX, D_NOISE, D_CUTOFF, D_AMP,
    // control-rate destinations
    D_LEVEL, D_B_DETUNE, D_B_PHASE, D_XMOD, D_A_OCT, D_B_OCT,
    D_A_SMOOTH, D_B_SMOOTH, D_A_STEPS, D_B_STEPS, D_A_TILT, D_B_TILT,
    D_A_ROTATE, D_B_ROTATE, D_A_DEPTH, D_B_DEPTH, D_A_OFFSET, D_B_OFFSET,
    D_RES, D_DRIVE, D_SLOPE, D_PAN, D_SH_RATE, D_SH_SLEW, D_UNI_DETUNE,
    D_LFO_RATE0,
    D_LFO_SHAPE0 = D_LFO_RATE0 + kNumLfos,
    D_LFO_PW0 = D_LFO_SHAPE0 + kNumLfos,
    D_A_SLIDER0 = D_LFO_PW0 + kNumLfos,
    D_B_SLIDER0 = D_A_SLIDER0 + kMaxSteps,
    D_COUNT = D_B_SLIDER0 + kMaxSteps
};
static_assert(D_COUNT <= 255, "destinations must fit a byte");
constexpr int kNumFastDests = 5;   // D_PITCH..D_AMP
inline bool isFastDest(int d) { return d >= D_PITCH && d <= D_AMP; }
std::string destName(int d);

struct ModSlot {
    uint8_t src = S_NONE;
    uint8_t dst = D_NONE;
    float amount = 0.f;   // -1..1 (depth)
};

// ---- Patch ----
struct Patch {
    char name[24];
    float p[NUM_PARAMS];
    float sliders[2][kMaxSteps];   // 0..1, 0.5 = zero volts
    ModSlot mod[kNumModSlots];
    void init();                   // defaults: a classic 10-step saw on both banks
};

// The sound actually played: A and B blended by the crossfader. It holds both patches'
// matrix slots (each faded by the crossfader) and both filter types, so a filter-type
// change can be crossfaded as audio rather than switched.
struct EffectivePatch {
    float p[NUM_PARAMS];
    float sliders[2][kMaxSteps];
    ModSlot mod[kNumModSlots * 2];
    int fltType[2], fltResp[2];   // A's and B's filter
    float fltBlend;               // 0 = A's filter only, 1 = B's only
};

// t = crossfader 0..1. fxFrom chooses which patch's effects settings are used (never blended).
void morphPatches(const Patch& a, const Patch& b, float t, int fxFrom, EffectivePatch& out);

// Param helpers
std::string formatParam(int id, float v);
float paramStep(int id, bool fine);       // increment for one button press
float clampParam(int id, float v);
bool isBankBParam(int id);

// Unit mappings used by DSP and display
float cutoffHz(float v);     // 0..1 -> 20 Hz..20 kHz
float envSeconds(float v);   // 0..1 -> 1 ms..10 s
float lfoHz(float v);        // 0..1 -> 0.01 Hz..2 kHz (well into audio range)
float delayMs(float v);      // 0..1 -> 10..2000 ms
float decaySeconds(float v); // 0..1 -> 0.2..20 s
float bassMult(float v);     // 0..1 -> 0.25..4
float flangerHz(float v);    // 0..1 -> 0.05..10 Hz
float flangerMs(float v);    // 0..1 -> 0.25..8 ms
float uniDetuneCents(float v);
float shDivBeats(int div);   // division -> length in quarter notes
