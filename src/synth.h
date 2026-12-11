// The Dek8 engine: 8 voices, each with a Double-Deka-style oscillator, noise, one of
// four filters, three envelopes, eight LFOs, a sample-and-hold and a 16-slot matrix
// (sample-accurate for pitch, A/B mix, noise, cutoff and amp), followed by a stereo
// effects chain whose order is set per patch.
#pragma once
#include "params.h"
#include "dsp/util.h"
#include "dsp/deka_osc.h"
#include "dsp/filters.h"
#include "dsp/modulators.h"
#include "dsp/fx_preamp.h"
#include "dsp/fx_flanger.h"
#include "dsp/fx_chorus.h"
#include "dsp/fx_delay.h"
#include "dsp/fx_reverb.h"
#include <cstdint>

constexpr int kBlock = 16;   // control-rate block (samples): 3 kHz at 48 kHz

struct Voice {
    int index = 0;
    int note = -1, chan = 0;
    bool gate = false;
    bool sustained = false;       // released while sustain pedal held
    float vel = 0.f, rnd = 0.f;
    float uniPos = 0.f;           // -1..1 position inside the unison stack
    int uniCount = 1;
    float pitch = 60.f, targetPitch = 60.f;
    float semisPrev = -1000.f;
    float drift = 0.f, driftTgt = 0.f;
    float ampPrev = 0.f, panL = 0.707f, panR = 0.707f, panNow = 0.f;
    float cutPrev = -1.f;
    float cutSm1 = -1.f, cutSm2 = 0.f;      // 2-pole glide on knob + controller cutoff
    float pressure = 0.f, slide = 0.f;
    float dst[D_COUNT] = {};                 // control-rate destinations (previous block)
    float fastSlowPrev[kNumFastDests] = {};  // control-rate part of audio-rate dests
    uint8_t fltUsed = 0;
    uint64_t age = 0;
    // sample and hold
    float shPhase = 0.f, shHeld = 0.f, shOut = 0.f;
    int64_t shBeatIdx = -1;
    bool shTrig = false;
    float lfoHzNow[kNumLfos] = {};
    // previous block of each bank, for S+H inputs taken from the oscillators
    float prevOsc[2][kBlock] = {};
    float lastOsc[2] = {0, 0};

    dsp::DekaOsc osc;
    dsp::Filter440 f440;
    dsp::Filter480 f480;
    dsp::FilterDelta fDelta;
    dsp::FilterQ150 fQ150;
    dsp::Adsr env1, env2, env3;
    dsp::Lfo lfo[kNumLfos];
    dsp::OnePole dcBlock, noiseLp;
    dsp::Rng rng;
    bool active() const { return env1.active(); }
};

// Snapshot the UI reads (written by the audio thread; plain floats are fine for display).
struct Monitor {
    bool voiceActive[kNumVoices] = {};
    int voiceNote[kNumVoices] = {};
    float voiceLevel[kNumVoices] = {};
    float voicePan[kNumVoices] = {};
    float voicePressure[kNumVoices] = {};
    float voiceBend[kNumVoices] = {};
    float liveSliders[2][kMaxSteps] = {};   // post-modulation slider positions, last-played voice
    int liveSteps[2] = {10, 10};
    float liveMix = 0.5f;
    float lfoVal[kNumLfos] = {};
    float shVal = 0.f;
    float env1 = 0, env2 = 0, env3 = 0;
    float liveCutoff = 0.5f;
    float scope[1024] = {};
    int scopePos = 0;
    float peakL = 0, peakR = 0;
    float bpm = 120.f;
    bool clockActive = false;
    int fxOrder[kNumFx] = {0, 1, 2, 3, 4};
};

class Synth {
public:
    void init(float sampleRate);

    // Two working patches; the voices play morphPatches(A, B, crossfader).
    Patch patchA, patchB;
    float morph = 0.f;          // crossfader position, set from the UI / MIDI
    float morphOffset = 0.f;    // spring-loaded stick offset
    int fxFrom = 0;             // effects settings come from patch A (0) or B (1)
    bool mpe = true;            // MIDI channel 1 = master, 2..16 = per-note channels

    void noteOn(int note, float vel, int ch = 0);
    void noteOff(int note, int ch = 0);
    void sustain(bool on);
    void allNotesOff();
    void panic();
    void pitchBend(int ch, float v);          // -1..1
    void channelPressure(int ch, float v);    // 0..1
    void polyPressure(int ch, int note, float v);
    void slide(int ch, float v);              // CC74, 0..1
    void setModWheel(float v) { modWheel = v; }
    void setJoy(float x, float y) { joyX = x; joyY = y; }
    void clockTick();
    void clockStart();

    // interleaved stereo float output
    void render(float* out, int frames);

    Monitor mon;
    const EffectivePatch& effective() const { return eff; }
    float morphValue() const { return dsp::clampf(morph + morphOffset, 0.f, 1.f); }
    float morphSmoothed() const { return morphCur; }

private:
    float sr = 48000.f;
    float cutCoef = 0.f;        // per-sample coefficient of the cutoff glide (set in init)
    Voice voices[kNumVoices];
    EffectivePatch eff;
    float morphCur = 0.f, effMorph = -1.f;
    uint64_t ageCounter = 0;
    float modWheel = 0, joyX = 0, joyY = 0;
    float chBend[16] = {}, chPressure[16] = {}, chSlide[16] = {};
    float polyAT[128] = {};
    bool sustainOn = false;
    int heldNotes[16], heldChans[16];
    int numHeld = 0;
    int lastVoice = 0;

    // routing analysis (per morph update)
    bool lfoFast[kNumLfos] = {};
    int shSyncLfo = -1;

    // global LFOs
    dsp::Lfo glfo[kNumLfos];
    float glfoBuf[kNumLfos][kBlock];
    float glfoVal[kNumLfos] = {};
    bool glfoWrap[kBlock];

    // clock
    double beatPos = 0.0;
    float clockBpm = 120.f;
    double lastTickTime = -1.0;
    int64_t clockTicks = 0;
    bool clockSnap = false;
    float clockAge = 10.f;

    // mixing / fx
    float mixL[kBlock], mixR[kBlock];
    float fxL[kBlock], fxR[kBlock];
    dsp::Preamp preamp;
    dsp::Flanger flanger;
    dsp::Chorus chorus;
    dsp::Delay delay;
    dsp::Reverb reverb;
    int fxOrder[kNumFx] = {0, 1, 2, 3, 4};
    float fxGain[kNumFx] = {};
    float orderGain = 1.f;
    bool orderFading = false;

    void updateEffective();
    void analyseRouting();
    void startVoice(Voice& v, int note, float vel, int ch, bool retrigger, int uniIdx, int uniCount);
    void releaseVoice(Voice& v);
    void renderVoice(Voice& v, int n, double beat0, double beatInc);
    void renderFx(int n);
    void applyFxParams();
    void pushHeld(int note, int ch);
    void removeHeld(int note, int ch);
};
