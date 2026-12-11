#include "synth.h"
#include <chrono>
#include <cmath>
#include <cstring>

using namespace dsp;

static double nowSeconds() {
    using namespace std::chrono;
    return duration<double>(steady_clock::now().time_since_epoch()).count();
}

void Synth::init(float sampleRate) {
    sr = sampleRate;
    cutCoef = 1.f - std::exp(-1.f / (0.008f * sr));   // 2 x 8 ms one-pole stages
    patchA.init();
    patchB.init();
    for (int i = 0; i < kNumVoices; i++) {
        Voice& v = voices[i];
        v.index = i;
        v.rng = Rng(0x9E3779B9u * (i + 1));
        for (int k = 0; k < kNumLfos; k++) {
            v.lfo[k].rng = Rng(0x1234567u + i * 7919u + k * 104729u);
            v.lfo[k].phase = v.rng.uni();   // FREE-mode LFOs start scattered
        }
        v.dcBlock.setLP(10.f, sr);
    }
    for (int k = 0; k < kNumLfos; k++) glfo[k].rng = Rng(0xABCDEFu + k * 31u);
    preamp.init(sr);
    flanger.init(sr);
    chorus.init(sr);
    delay.init(sr);
    reverb.init(sr);
    updateEffective();
}

// ---------------- MIDI-facing state ----------------

void Synth::pitchBend(int ch, float v) { chBend[mpe ? (ch & 15) : 0] = v; }
void Synth::channelPressure(int ch, float v) { chPressure[mpe ? (ch & 15) : 0] = v; }
void Synth::slide(int ch, float v) { chSlide[mpe ? (ch & 15) : 0] = v; }
void Synth::polyPressure(int, int note, float v) { polyAT[note & 127] = v; }

void Synth::clockTick() {
    double t = nowSeconds();
    if (lastTickTime > 0.0) {
        double dt = t - lastTickTime;
        if (dt > 0.0005 && dt < 0.25) {
            float bpm = (float)(60.0 / (dt * 24.0));
            clockBpm += (bpm - clockBpm) * 0.1f;
        }
    }
    lastTickTime = t;
    clockTicks++;
    clockSnap = true;
    clockAge = 0.f;
}

void Synth::clockStart() { clockTicks = 0; beatPos = 0.0; clockSnap = true; }

// ---------------- note handling ----------------

void Synth::pushHeld(int note, int ch) {
    removeHeld(note, ch);
    if (numHeld < 16) { heldNotes[numHeld] = note; heldChans[numHeld] = ch; numHeld++; }
}
void Synth::removeHeld(int note, int ch) {
    for (int i = 0; i < numHeld; i++)
        if (heldNotes[i] == note && heldChans[i] == ch) {
            for (int j = i; j < numHeld - 1; j++) { heldNotes[j] = heldNotes[j + 1]; heldChans[j] = heldChans[j + 1]; }
            numHeld--;
            return;
        }
}

void Synth::startVoice(Voice& v, int note, float vel, int ch, bool retrigger, int uniIdx, int uniCount) {
    const float* p = eff.p;
    bool wasIdle = !v.active();
    v.note = note;
    v.chan = ch;
    v.vel = vel;
    v.gate = true;
    v.sustained = false;
    v.targetPitch = (float)note;
    v.uniCount = uniCount;
    v.uniPos = uniCount > 1 ? 2.f * uniIdx / (uniCount - 1) - 1.f : 0.f;
    if (wasIdle || p[GLIDE] < 0.001f) v.pitch = (float)note;
    v.age = ++ageCounter;
    lastVoice = v.index;
    if (!retrigger) return;   // legato: keep envelopes running
    v.rnd = v.rng.bi();
    if (wasIdle) {
        v.osc.reset(p[OSC_B_PHASE]);
        v.fltUsed = 0;
        v.ampPrev = 0.f;
        v.cutPrev = -1.f;
        v.cutSm1 = -1.f;
        v.semisPrev = -1000.f;
        v.pressure = 0.f;
        std::memset(v.dst, 0, sizeof v.dst);
        std::memset(v.fastSlowPrev, 0, sizeof v.fastSlowPrev);
    }
    v.env1.gate(true);
    v.env2.gate(true);
    v.env3.gate(true);
    for (int k = 0; k < kNumLfos; k++)
        if ((int)p[LFO1_MODE + k * kLfoStride] == 0) v.lfo[k].reset(0.f);
    if ((int)p[SH_SYNC] == 1) { v.shPhase = 0.f; v.shTrig = true; }
}

void Synth::releaseVoice(Voice& v) {
    v.gate = false;
    v.env1.gate(false); v.env2.gate(false); v.env3.gate(false);
}

void Synth::noteOn(int note, float vel, int ch) {
    if (!mpe) ch = 0;
    ch &= 15;
    note &= 127;
    polyAT[note] = 0.f;
    int U = (int)std::lround(clampf(eff.p[UNISON], 1.f, 8.f));
    int mode = (int)eff.p[VOICE_MODE];
    if (mode != 0) {
        bool legato = mode == 2 && numHeld > 0 && voices[0].gate;
        pushHeld(note, ch);
        for (int i = 0; i < kNumVoices; i++) {
            if (i < U) startVoice(voices[i], note, vel, ch, !legato, i, U);
            else if (voices[i].gate) releaseVoice(voices[i]);
        }
        return;
    }
    // poly: a repeated note restarts the voices already playing it
    bool found = false;
    for (auto& v : voices)
        if (v.active() && v.note == note && v.chan == ch) {
            startVoice(v, note, vel, ch, true, (int)std::lround((v.uniPos + 1.f) * 0.5f * (v.uniCount - 1)), v.uniCount);
            found = true;
        }
    if (found) return;
    bool taken[kNumVoices] = {};
    for (int u = 0; u < U; u++) {
        int best = -1;
        uint64_t bestScore = ~0ull;
        for (int i = 0; i < kNumVoices; i++) {
            if (taken[i]) continue;
            const Voice& v = voices[i];
            // free voices first, then released ones, then the oldest sounding voice
            uint64_t cls = !v.active() ? 0 : (!v.gate ? 1 : 2);
            uint64_t score = (cls << 60) | (v.age & ((1ull << 60) - 1));
            if (score < bestScore) { bestScore = score; best = i; }
        }
        if (best < 0) break;
        taken[best] = true;
        startVoice(voices[best], note, vel, ch, true, u, U);
    }
}

void Synth::noteOff(int note, int ch) {
    if (!mpe) ch = 0;
    ch &= 15;
    note &= 127;
    polyAT[note] = 0.f;
    int mode = (int)eff.p[VOICE_MODE];
    if (mode != 0) {
        removeHeld(note, ch);
        if (voices[0].note != note || voices[0].chan != ch) return;
        int U = voices[0].uniCount;
        for (int i = 0; i < U && i < kNumVoices; i++) {
            Voice& v = voices[i];
            if (numHeld > 0) {
                startVoice(v, heldNotes[numHeld - 1], v.vel, heldChans[numHeld - 1], mode == 1, i, U);
            } else if (sustainOn) {
                v.sustained = true;
            } else {
                releaseVoice(v);
            }
        }
        return;
    }
    for (auto& v : voices) {
        if (v.note == note && v.chan == ch && v.gate) {
            if (sustainOn) { v.sustained = true; continue; }
            releaseVoice(v);
        }
    }
}

void Synth::sustain(bool on) {
    sustainOn = on;
    if (on) return;
    for (auto& v : voices)
        if (v.sustained) { v.sustained = false; releaseVoice(v); }
}

void Synth::allNotesOff() {
    numHeld = 0;
    sustainOn = false;
    for (auto& v : voices) { v.sustained = false; releaseVoice(v); }
}

void Synth::panic() {
    allNotesOff();
    for (auto& v : voices) {
        v.env1.kill(); v.env2.kill(); v.env3.kill();
        v.f440.reset(); v.f480.reset(); v.fDelta.reset(); v.fQ150.reset();
    }
    std::memset(chBend, 0, sizeof chBend);
    std::memset(chPressure, 0, sizeof chPressure);
    std::memset(polyAT, 0, sizeof polyAT);
    preamp.clear(); flanger.clear(); chorus.clear(); delay.clear(); reverb.clear();
}

// ---------------- setup per morph update ----------------

void Synth::updateEffective() {
    morphPatches(patchA, patchB, morphCur, fxFrom, eff);
    effMorph = morphCur;
    analyseRouting();
    applyFxParams();
}

void Synth::analyseRouting() {
    for (int k = 0; k < kNumLfos; k++) lfoFast[k] = false;
    for (const ModSlot& m : eff.mod) {
        if (m.amount == 0.f || m.dst == D_NONE) continue;
        if (m.src >= S_LFO1 && m.src <= S_LFO8 && isFastDest(m.dst)) lfoFast[m.src - S_LFO1] = true;
    }
    int in = (int)eff.p[SH_INPUT];
    if (in < kNumLfos) lfoFast[in] = true;
    int sync = (int)eff.p[SH_SYNC];
    shSyncLfo = sync >= 3 ? sync - 3 : -1;
    if (shSyncLfo >= 0) lfoFast[shSyncLfo] = true;
}

void Synth::applyFxParams() {
    const float* p = eff.p;
    preamp.drive = p[PRE_DRIVE]; preamp.character = p[PRE_CHAR]; preamp.tone = p[PRE_TONE]; preamp.level = p[PRE_LEVEL];
    flanger.speed = p[FLG_SPEED]; flanger.width = p[FLG_WIDTH]; flanger.regen = p[FLG_REGEN];
    flanger.dtime = p[FLG_DTIME]; flanger.starve = p[FLG_STARVE]; flanger.stereo = p[FLG_STEREO]; flanger.mix = p[FLG_MIX];
    chorus.mode = (int)p[CHO_MODE]; chorus.hiss = p[CHO_HISS]; chorus.mix = p[CHO_MIX];
    delay.mode = (int)p[DLY_MODE]; delay.timeL = p[DLY_TIME_L]; delay.timeR = p[DLY_TIME_R];
    delay.fdbk = p[DLY_FDBK]; delay.wow = p[DLY_WOW]; delay.age = p[DLY_AGE];
    delay.locut = p[DLY_LOWCUT]; delay.hicut = p[DLY_HICUT]; delay.ping = p[DLY_PING];
    delay.diffusion = p[DLY_DIFF]; delay.mix = p[DLY_MIX];
    reverb.mode = (int)p[REV_MODE]; reverb.color = (int)p[REV_COLOR]; reverb.mix = p[REV_MIX];
    reverb.predelay = p[REV_PREDLY]; reverb.decay = p[REV_DECAY]; reverb.size = p[REV_SIZE];
    reverb.attack = p[REV_ATTACK]; reverb.ediff = p[REV_EDIFF]; reverb.ldiff = p[REV_LDIFF];
    reverb.modRate = p[REV_MODRATE]; reverb.modDepth = p[REV_MODDEPTH]; reverb.hicut = p[REV_HICUT];
    reverb.locut = p[REV_LOWCUT]; reverb.bass = p[REV_BASS];
}

// ---------------- rendering ----------------

void Synth::render(float* out, int frames) {
    bool first = true;
    int done = 0;
    // clock state (tempo from MIDI clock if it is running, else 120 BPM)
    clockAge += (float)frames / sr;
    bool clockOn = clockAge < 0.5f;
    float bpm = clockOn ? clockBpm : 120.f;
    mon.bpm = bpm;
    mon.clockActive = clockOn;
    if (clockSnap) { beatPos = (double)clockTicks / 24.0; clockSnap = false; }

    while (done < frames) {
        int n = std::min(kBlock, frames - done);
        // crossfader: smoothed at control rate (~10 ms), patch re-blended every block while moving
        float tgt = morphValue();
        morphCur += (tgt - morphCur) * 0.035f;
        if (std::fabs(tgt - morphCur) < 1e-5f) morphCur = tgt;
        if (first || morphCur != effMorph) updateEffective();
        first = false;
        const float* p = eff.p;

        std::memset(mixL, 0, sizeof(float) * n);
        std::memset(mixR, 0, sizeof(float) * n);
        double beatInc = bpm / 60.0 / sr;

        // global LFOs (MODE = GLOBAL): one per patch, shared by every voice
        for (int k = 0; k < kNumLfos; k++) {
            int base = LFO1_RATE + k * kLfoStride;
            if ((int)p[base + 4] != 2) continue;
            float hz = lfoHz(p[base]);
            bool stepped = p[base + 3] > 0.5f;
            if (lfoFast[k]) {
                float inc = hz / sr;
                for (int i = 0; i < n; i++) {
                    bool w;
                    glfoBuf[k][i] = glfo[k].tick(inc, p[base + 1], stepped, p[base + 2], inc, &w);
                    if (k == shSyncLfo) glfoWrap[i] = w;
                }
                glfoVal[k] = glfoBuf[k][n - 1];
            } else {
                glfoVal[k] = glfo[k].tick(hz * n / sr, p[base + 1], stepped, p[base + 2], 0.f);
            }
        }

        for (auto& v : voices) {
            if (!v.active()) { mon.voiceActive[v.index] = false; continue; }
            renderVoice(v, n, beatPos, beatInc);
        }
        beatPos += beatInc * n;

        // scope (pre-fx mono)
        for (int i = 0; i < n; i++) {
            mon.scope[mon.scopePos] = 0.5f * (mixL[i] + mixR[i]);
            mon.scopePos = (mon.scopePos + 1) & 1023;
        }
        renderFx(n);
        float master = p[MASTER] * p[MASTER] * 1.6f;
        float pkL = mon.peakL * 0.985f, pkR = mon.peakR * 0.985f;
        for (int i = 0; i < n; i++) {
            float l = fastTanh(mixL[i] * master), r = fastTanh(mixR[i] * master);
            out[(done + i) * 2] = l;
            out[(done + i) * 2 + 1] = r;
            pkL = std::max(pkL, std::fabs(l));
            pkR = std::max(pkR, std::fabs(r));
        }
        mon.peakL = pkL; mon.peakR = pkR;
        done += n;
    }
}

// Effects in the patch's order. Each effect fades in/out over ~10 ms when bypassed, and
// a change of order dips the output for a few ms so the swap doesn't click.
void Synth::renderFx(int n) {
    const float* p = eff.p;
    // sanitise the order into a permutation
    int want[kNumFx], k = 0;
    bool used[kNumFx] = {};
    for (int s = 0; s < kNumFx; s++) {
        int id = (int)p[FX_ORDER1 + s];
        if (id >= 0 && id < kNumFx && !used[id]) { want[k++] = id; used[id] = true; }
    }
    for (int id = 0; id < kNumFx; id++) if (!used[id]) want[k++] = id;
    bool differs = std::memcmp(want, fxOrder, sizeof want) != 0;
    if (differs) orderFading = true;
    float gStep = (float)n / (0.006f * sr);
    if (orderFading) {
        orderGain -= gStep;
        if (orderGain <= 0.f) {
            orderGain = 0.f;
            std::memcpy(fxOrder, want, sizeof want);
            orderFading = false;
        }
    } else if (orderGain < 1.f) orderGain = std::min(1.f, orderGain + gStep);
    std::memcpy(mon.fxOrder, fxOrder, sizeof fxOrder);

    static const int onParam[kNumFx] = {PRE_ON, FLG_ON, CHO_ON, DLY_ON, REV_ON};
    float fStep = (float)n / (0.01f * sr);
    for (int s = 0; s < kNumFx; s++) {
        int id = fxOrder[s];
        float target = p[onParam[id]] > 0.5f ? 1.f : 0.f;
        float g0 = fxGain[id];
        float g1 = target > g0 ? std::min(target, g0 + fStep) : std::max(target, g0 - fStep);
        fxGain[id] = g1;
        if (g0 <= 0.f && g1 <= 0.f) continue;
        std::memcpy(fxL, mixL, sizeof(float) * n);
        std::memcpy(fxR, mixR, sizeof(float) * n);
        switch (id) {
            case FX_PREAMP: preamp.process(fxL, fxR, n); break;
            case FX_FLANGER: flanger.process(fxL, fxR, n); break;
            case FX_CHORUS: chorus.process(fxL, fxR, n); break;
            case FX_DELAY: delay.process(fxL, fxR, n); break;
            case FX_REVERB: reverb.process(fxL, fxR, n); break;
        }
        float gs = (g1 - g0) / n, g = g0;
        for (int i = 0; i < n; i++) {
            g += gs;
            mixL[i] += g * (fxL[i] - mixL[i]);
            mixR[i] += g * (fxR[i] - mixR[i]);
        }
        if (g1 <= 0.f) {   // fully bypassed: clear so re-enabling doesn't replay an old tail
            switch (id) {
                case FX_PREAMP: preamp.clear(); break;
                case FX_FLANGER: flanger.clear(); break;
                case FX_CHORUS: chorus.clear(); break;
                case FX_DELAY: delay.clear(); break;
                case FX_REVERB: reverb.clear(); break;
            }
        }
    }
    if (orderGain < 1.f || orderFading) {
        for (int i = 0; i < n; i++) { mixL[i] *= orderGain; mixR[i] *= orderGain; }
    }
}

// Computes modulation, then renders one voice for n samples into mixL/mixR.
void Synth::renderVoice(Voice& v, int n, double beat0, double beatInc) {
    const float* p = eff.p;
    const float dt = n / sr;
    const bool isLast = v.index == lastVoice;
    const float invN = 1.f / n;

    // --- per-note expression (MPE) ---
    int ch = v.chan;
    float pressTgt = polyAT[v.note & 127];
    pressTgt = std::max(pressTgt, chPressure[0]);
    if (ch != 0) pressTgt = std::max(pressTgt, chPressure[ch]);
    v.pressure += (pressTgt - v.pressure) * std::min(1.f, dt * 120.f);
    v.slide = ch != 0 ? chSlide[ch] : chSlide[0];
    float noteBendRaw = ch != 0 ? chBend[ch] : 0.f;

    // --- envelopes (ENV1 runs per sample in the amp loop) ---
    v.env1.set(envSeconds(p[ENV1_A]), envSeconds(p[ENV1_D]), p[ENV1_S], envSeconds(p[ENV1_R]), sr);
    v.env2.set(envSeconds(p[ENV2_A]), envSeconds(p[ENV2_D]), p[ENV2_S], envSeconds(p[ENV2_R]), sr);
    v.env3.set(envSeconds(p[ENV3_A]), envSeconds(p[ENV3_D]), p[ENV3_S], envSeconds(p[ENV3_R]), sr);
    float e1 = v.env1.value;
    float e2 = v.env2.tickN(n);
    float e3 = v.env3.tickN(n);

    // --- LFOs: per-sample when they feed an audio-rate destination, else per block ---
    float lfoBuf[kNumLfos][kBlock];
    const float* lfoPtr[kNumLfos];
    float lfoVal[kNumLfos];
    bool syncWrap[kBlock] = {};
    for (int k = 0; k < kNumLfos; k++) {
        int base = LFO1_RATE + k * kLfoStride;
        if ((int)p[base + 4] == 2) {
            lfoPtr[k] = lfoFast[k] ? glfoBuf[k] : nullptr;
            lfoVal[k] = glfoVal[k];
            v.lfoHzNow[k] = lfoHz(p[base]);
            if (k == shSyncLfo) for (int i = 0; i < n; i++) syncWrap[i] = lfoFast[k] && glfoWrap[i];
            continue;
        }
        float hz = lfoHz(clampf(p[base] + v.dst[D_LFO_RATE0 + k], 0.f, 1.f));
        v.lfoHzNow[k] = hz;
        float shp = clampf(p[base + 1] + v.dst[D_LFO_SHAPE0 + k] * 5.f, 0.f, 5.f);
        float pw = clampf(p[base + 2] + v.dst[D_LFO_PW0 + k], 0.02f, 0.98f);
        bool stepped = p[base + 3] > 0.5f;
        Lfo& l = v.lfo[k];
        if (lfoFast[k]) {
            float inc = hz / sr;
            for (int i = 0; i < n; i++) {
                bool w;
                lfoBuf[k][i] = l.tick(inc, shp, stepped, pw, inc, &w);
                if (k == shSyncLfo) syncWrap[i] = w;
            }
            lfoPtr[k] = lfoBuf[k];
            lfoVal[k] = lfoBuf[k][n - 1];
        } else {
            lfoPtr[k] = nullptr;
            lfoVal[k] = l.tick(hz * dt, shp, stepped, pw, 0.f);
        }
    }

    // --- noise ---
    float noise[kBlock];
    for (int i = 0; i < n; i++) noise[i] = v.rng.bi();

    // --- sample and hold ---
    float shBuf[kBlock];
    {
        int in = (int)p[SH_INPUT];
        int sync = (int)p[SH_SYNC];
        float hz = lfoHz(clampf(p[SH_RATE] + v.dst[D_SH_RATE], 0.f, 1.f));
        if (sync >= 3) hz = v.lfoHzNow[sync - 3];
        float slew = clampf(p[SH_GLIDE] + v.dst[D_SH_SLEW], 0.f, 1.f);
        float slewC = slew < 0.001f ? 1.f : 1.f - std::exp(-1.f / (slew * slew * 0.5f * sr + 1.f));
        double divBeats = shDivBeats((int)p[SH_DIV]);
        float inc = hz / sr;
        for (int i = 0; i < n; i++) {
            bool trig = false;
            if (v.shTrig) { trig = true; v.shTrig = false; }
            if (sync == 2) {           // MIDI clock (or 120 BPM when no clock is running)
                int64_t idx = (int64_t)std::floor((beat0 + beatInc * i) / divBeats);
                if (idx != v.shBeatIdx) { v.shBeatIdx = idx; trig = true; }
            } else if (sync >= 3) {    // locked to an LFO's cycle
                if (syncWrap[i]) trig = true;
            } else {                   // FREE / KEY: internal rate
                v.shPhase += inc;
                if (v.shPhase >= 1.f) { v.shPhase -= std::floor(v.shPhase); trig = true; }
            }
            if (trig) {
                float x;
                if (in < kNumLfos) x = lfoPtr[in] ? lfoPtr[in][i] : lfoVal[in];
                else switch (in) {
                    case 8: x = noise[i]; break;
                    case 9: x = v.prevOsc[0][i]; break;
                    case 10: x = v.prevOsc[1][i]; break;
                    case 11: x = e2 * 2.f - 1.f; break;
                    default: x = e3 * 2.f - 1.f; break;
                }
                v.shHeld = x;
            }
            v.shOut += (v.shHeld - v.shOut) * slewC;
            shBuf[i] = v.shOut;
        }
    }

    // --- modulation matrix ---
    float src[S_COUNT];
    src[S_NONE] = 0.f;
    for (int k = 0; k < kNumLfos; k++) src[S_LFO1 + k] = lfoVal[k];
    src[S_ENV1] = e1;
    src[S_ENV2] = e2;
    src[S_ENV3] = e3;
    src[S_SH] = shBuf[n - 1];
    src[S_OSC_A] = v.lastOsc[0];
    src[S_OSC_B] = v.lastOsc[1];
    src[S_NOISE] = noise[n - 1];
    src[S_VELOCITY] = v.vel;
    src[S_KEY] = (v.pitch - 60.f) / 60.f;
    src[S_PRESSURE] = v.pressure;
    src[S_SLIDE] = v.slide;
    src[S_NOTEBEND] = noteBendRaw;
    src[S_MODWHEEL] = modWheel;
    src[S_JOY_X] = joyX;
    src[S_JOY_Y] = joyY;
    src[S_RANDOM] = v.rnd;
    src[S_VOICE] = (float)v.index / (kNumVoices - 1) * 2.f - 1.f;
    src[S_UNISON] = v.uniPos;

    float dstNew[D_COUNT];
    std::memset(dstNew, 0, sizeof dstNew);
    float slowFast[kNumFastDests] = {};
    float cutCtl = 0.f;   // MIDI / stick controllers routed to cutoff (smoothed with the knob)
    float fastBuf[kNumFastDests][kBlock];
    bool fastUsed[kNumFastDests] = {};
    float oscFm[2] = {0.f, 0.f};
    struct Deferred { int bank, fd; float amt; } deferred[kNumModSlots * 2];
    int numDeferred = 0;
    auto fastAdd = [&](int fd, const float* buf, float amt) {
        if (!fastUsed[fd]) { std::memset(fastBuf[fd], 0, sizeof(float) * n); fastUsed[fd] = true; }
        for (int i = 0; i < n; i++) fastBuf[fd][i] += buf[i] * amt;
    };
    for (const ModSlot& m : eff.mod) {
        if (m.src == S_NONE || m.dst == D_NONE || m.amount == 0.f) continue;
        if (m.src >= S_COUNT || m.dst >= D_COUNT) continue;
        if (isFastDest(m.dst)) {
            int fd = m.dst - D_PITCH;
            if (m.src == S_OSC_A || m.src == S_OSC_B) {
                int bank = m.src - S_OSC_A;
                if (m.dst == D_PITCH) oscFm[bank] += m.amount;
                else deferred[numDeferred++] = {bank, fd, m.amount};
            } else if (m.src >= S_LFO1 && m.src <= S_LFO8 && lfoPtr[m.src - S_LFO1]) {
                fastAdd(fd, lfoPtr[m.src - S_LFO1], m.amount);
            } else if (m.src == S_SH) {
                fastAdd(fd, shBuf, m.amount);
            } else if (m.src == S_NOISE) {
                fastAdd(fd, noise, m.amount);
            } else if (m.dst == D_CUTOFF && m.src >= S_PRESSURE && m.src <= S_JOY_Y) {
                // pressure, slide, note bend, mod wheel, sticks: 7-bit / frame-rate steps
                cutCtl += src[m.src] * m.amount;
            } else {
                slowFast[fd] += src[m.src] * m.amount;
            }
        } else {
            dstNew[m.dst] += src[m.src] * m.amount;
        }
    }
    std::memcpy(v.dst, dstNew, sizeof dstNew);
    const float* dst = v.dst;
    // control-rate parts of the audio-rate destinations ramp across the block
    float sfFrom[kNumFastDests], sfStep[kNumFastDests];
    for (int d = 0; d < kNumFastDests; d++) {
        sfFrom[d] = v.fastSlowPrev[d];
        sfStep[d] = (slowFast[d] - sfFrom[d]) * invN;
        v.fastSlowPrev[d] = slowFast[d];
    }
    auto fastAt = [&](int d, int i) {
        float x = sfFrom[d] + sfStep[d] * (i + 1);
        if (fastUsed[d]) x += fastBuf[d][i];
        return x;
    };

    // --- pitch ---
    if (v.pitch != v.targetPitch) {
        float gt = p[GLIDE] * p[GLIDE] * 2.f;
        if (gt < 0.001f) v.pitch = v.targetPitch;
        else {
            float c = 1.f - std::exp(-dt / (gt * 0.3f));
            v.pitch += (v.targetPitch - v.pitch) * c;
            if (std::fabs(v.targetPitch - v.pitch) < 0.001f) v.pitch = v.targetPitch;
        }
    }
    if (v.rng.uni() < dt * 2.f) v.driftTgt = v.rng.bi();
    v.drift += (v.driftTgt - v.drift) * std::min(1.f, dt * 1.5f);
    float uniDet = uniDetuneCents(clampf(p[UNI_DETUNE] + dst[D_UNI_DETUNE], 0.f, 1.f)) * 0.01f * v.uniPos;
    float semis = v.pitch + p[OSC_TUNE] + p[OSC_FINE] * 0.01f + chBend[0] * p[BEND_RANGE] +
                  noteBendRaw * p[MPE_RANGE] + uniDet + v.drift * p[DRIFT] * 0.15f;
    if (v.semisPrev < -999.f) v.semisPrev = semis;
    float freq[kBlock];
    {
        float sStep = (semis - v.semisPrev) * invN;
        for (int i = 0; i < n; i++) freq[i] = mtof(v.semisPrev + sStep * (i + 1) + 24.f * fastAt(0, i));
        v.semisPrev = semis;
    }

    // --- slider banks with per-slider and whole-bank modulation ---
    float vals[2][kMaxSteps];
    DekaBankSettings bank[2];
    for (int b = 0; b < 2; b++) {
        int stepsP = b ? OSC_B_STEPS : OSC_A_STEPS;
        int N = (int)std::lround(p[stepsP] + dst[b ? D_B_STEPS : D_A_STEPS] * 30.f);
        N = std::max(2, std::min(kMaxSteps, N));
        float rot = dst[b ? D_B_ROTATE : D_A_ROTATE] * N;
        float tilt = dst[b ? D_B_TILT : D_A_TILT];
        float depth = 1.f + dst[b ? D_B_DEPTH : D_A_DEPTH] * 2.f;
        float offs = dst[b ? D_B_OFFSET : D_A_OFFSET];
        int slider0 = b ? D_B_SLIDER0 : D_A_SLIDER0;
        const float* raw = eff.sliders[b];
        for (int i = 0; i < N; i++) {
            float pos = (float)i + rot;
            pos -= std::floor(pos / N) * N;
            int i0 = (int)pos;
            float fr = pos - i0;
            int i1 = (i0 + 1) % N;
            i0 %= N;
            float s = raw[i0] + (raw[i1] - raw[i0]) * fr;
            s += dst[slider0 + i];
            s += tilt * ((float)i / (N - 1) - 0.5f) * 2.f;
            s += offs;
            s = 0.5f + (s - 0.5f) * depth;
            s = clampf(s, 0.f, 1.f);
            vals[b][i] = s * 2.f - 1.f;
            if (isLast) mon.liveSliders[b][i] = s;
        }
        if (isLast) mon.liveSteps[b] = N;
        int octP = b ? OSC_B_OCT : OSC_A_OCT;
        bank[b].steps = N;
        bank[b].values = vals[b];
        bank[b].octMul = fastExp2(clampf(p[octP] + dst[b ? D_B_OCT : D_A_OCT] * 3.f, -5.f, 5.f));
        bank[b].smooth = clampf(p[b ? OSC_B_GLIDE : OSC_A_GLIDE] + dst[b ? D_B_SMOOTH : D_A_SMOOTH], 0.f, 1.f);
    }
    float detRatio = semisToRatio((p[OSC_B_DETUNE] + dst[D_B_DETUNE] * 100.f) * 0.01f);
    v.osc.setBPhase(p[OSC_B_PHASE] + dst[D_B_PHASE]);
    float xmod = clampf(p[OSC_XMOD] + dst[D_XMOD], 0.f, 1.f);

    // --- oscillator ---
    float bufA[kBlock], bufB[kBlock];
    v.osc.render(bufA, bufB, n, sr, freq, bank[0], bank[1], detRatio, xmod, oscFm[0], oscFm[1]);
    std::memcpy(v.prevOsc[0], bufA, sizeof(float) * n);
    std::memcpy(v.prevOsc[1], bufB, sizeof(float) * n);
    for (int i = n; i < kBlock; i++) { v.prevOsc[0][i] = bufA[n - 1]; v.prevOsc[1][i] = bufB[n - 1]; }
    v.lastOsc[0] = bufA[n - 1];
    v.lastOsc[1] = bufB[n - 1];
    for (int k = 0; k < numDeferred; k++)
        fastAdd(deferred[k].fd, deferred[k].bank ? bufB : bufA, deferred[k].amt);

    // --- A/B mix (audio-rate modulatable), level, noise ---
    float vbuf[kBlock];
    float level = clampf(p[OSC_LEVEL] + dst[D_LEVEL], 0.f, 1.f);
    float color = p[NOISE_COLOR];
    v.noiseLp.setLP(18000.f * std::pow(0.02f, color), sr);
    float noiseComp = 1.f + color * 2.5f;
    float mixNow = 0.f;
    for (int i = 0; i < n; i++) {
        float m = clampf(p[OSC_MIX] + fastAt(1, i), 0.f, 1.f);
        float na = clampf(p[OSC_NOISE] + fastAt(2, i), 0.f, 1.f);
        float nl = v.noiseLp.lp(noise[i]);
        float nz = noise[i] + color * (nl * noiseComp - noise[i]);
        float x = (bufA[i] + (bufB[i] - bufA[i]) * m) * level + nz * na * 0.7f;
        vbuf[i] = v.dcBlock.hp(x);
        mixNow = m;
    }
    if (isLast) mon.liveMix = mixNow;

    // --- filter (per-sample cutoff) ---
    // The CUTOFF knob (and crossfader) plus MIDI/stick controllers routed to cutoff arrive in
    // steps: D-pad increments, 30 fps stick updates, 7-bit CCs, one update per audio buffer.
    // That part glides through a 2-pole smoother (2 x 8 ms), so sweeps have no zipper steps.
    // Envelope, key, velocity and LFO/audio-rate modulation stay unsmoothed and sharp.
    float cutKnob = p[FLT_CUTOFF] + cutCtl;
    float cutN = e2 * p[FLT_ENV] +
                 p[FLT_KEYTRK] * (v.pitch - 60.f) / 119.6f + (v.vel - 0.5f) * p[FLT_VEL] * 0.4f;
    if (v.cutPrev < -0.5f) v.cutPrev = cutN;
    if (v.cutSm1 < -0.5f) v.cutSm1 = v.cutSm2 = cutKnob;
    float cutHz[kBlock];
    {
        float cStep = (cutN - v.cutPrev) * invN;
        float s1 = v.cutSm1, s2 = v.cutSm2;
        const float k = cutCoef;
        for (int i = 0; i < n; i++) {
            s1 += (cutKnob - s1) * k;
            s2 += (s1 - s2) * k;
            float c = clampf(s2 + v.cutPrev + cStep * (i + 1) + fastAt(3, i), 0.f, 1.05f);
            cutHz[i] = 20.f * fastExp2(c * 9.9657843f);
        }
        v.cutSm1 = s1; v.cutSm2 = s2;
        if (isLast) mon.liveCutoff = clampf(s2 + cutN + slowFast[3], 0.f, 1.05f);
        v.cutPrev = cutN;
    }
    float res = clampf(p[FLT_RES] + dst[D_RES], 0.f, 1.02f);
    float drive = clampf(p[FLT_DRIVE] + dst[D_DRIVE] * 2.f, 0.f, 2.f);
    float poles = clampf(p[FLT_SLOPE] + dst[D_SLOPE] * 2.f, 2.f, 4.f);
    uint8_t used = 0;
    auto runFilter = [&](int type, int resp, float* buf) {
        uint8_t bit = (uint8_t)(1u << type);
        bool fresh = !(v.fltUsed & bit);
        used |= bit;
        switch (type) {
            case FT_440: if (fresh) v.f440.reset(); v.f440.process(buf, n, sr, cutHz, res, drive, poles); break;
            case FT_480: if (fresh) v.f480.reset(); v.f480.process(buf, n, sr, cutHz, res, drive, resp == 1); break;
            case FT_DELTA: if (fresh) v.fDelta.reset(); v.fDelta.process(buf, n, sr, cutHz, res, drive, resp == 1); break;
            default: if (fresh) v.fQ150.reset(); v.fQ150.process(buf, n, sr, cutHz, res, drive); break;
        }
    };
    float fb = eff.fltBlend;
    if (fb <= 0.002f) runFilter(eff.fltType[0], eff.fltResp[0], vbuf);
    else if (fb >= 0.998f) runFilter(eff.fltType[1], eff.fltResp[1], vbuf);
    else {
        // crossfader between two different filters: run both, crossfade the audio
        float other[kBlock];
        std::memcpy(other, vbuf, sizeof(float) * n);
        runFilter(eff.fltType[0], eff.fltResp[0], vbuf);
        runFilter(eff.fltType[1], eff.fltResp[1], other);
        float ga = fastSin2Pi(0.25f - fb * 0.25f), gb = fastSin2Pi(fb * 0.25f);
        for (int i = 0; i < n; i++) vbuf[i] = vbuf[i] * ga + other[i] * gb;
    }
    v.fltUsed = used;

    // --- amp & pan ---
    float velAmp = 1.f - p[AMP_VEL] + p[AMP_VEL] * v.vel;
    float ampBase = velAmp * 0.32f / std::sqrt((float)v.uniCount);
    float panSum = (p[PAN_ON] > 0.5f ? p[PAN1 + v.index] : 0.f) + v.uniPos * p[UNI_SPREAD] * 0.7f + dst[D_PAN];
    float pan = clampf(panSum, -0.7f, 0.7f);   // never more than 70% to either side
    float ang = (pan + 1.f) * 0.25f * kPi;
    float pl = std::cos(ang), pr = std::sin(ang);
    float lStep = (pl - v.panL) * invN, rStep = (pr - v.panR) * invN;
    float gl = v.panL, gr = v.panR;
    float ab = v.ampPrev, abStep = (ampBase - v.ampPrev) * invN;
    for (int i = 0; i < n; i++) {
        gl += lStep; gr += rStep; ab += abStep;
        float a = ab * clampf(1.f + fastAt(4, i), 0.f, 2.f);
        float s = vbuf[i] * v.env1.tick() * a;
        mixL[i] += s * gl;
        mixR[i] += s * gr;
    }
    v.ampPrev = ampBase; v.panL = pl; v.panR = pr; v.panNow = pan;

    if (isLast) {
        mon.env1 = v.env1.value; mon.env2 = e2; mon.env3 = e3;
        for (int k = 0; k < kNumLfos; k++) mon.lfoVal[k] = lfoVal[k];
        mon.shVal = shBuf[n - 1];
    }
    mon.voiceActive[v.index] = v.active();
    mon.voiceNote[v.index] = v.note;
    mon.voiceLevel[v.index] = v.env1.value;
    mon.voicePan[v.index] = pan;
    mon.voicePressure[v.index] = v.pressure;
    mon.voiceBend[v.index] = noteBendRaw * p[MPE_RANGE];
}
