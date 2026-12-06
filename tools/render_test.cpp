// Offline engine test: plays a chord through every factory preset (with MPE-style
// per-note pressure and bend, and a crossfade to another preset), writes WAVs to the
// given folder and prints level / NaN / timing stats. No audio device needed.
#include "../src/synth.h"
#include "../src/presets.h"
#include <chrono>
#include <cmath>
#include <cstdio>
#include <string>
#include <vector>

static void writeWav(const std::string& path, const std::vector<float>& s, int sr) {
    FILE* f = std::fopen(path.c_str(), "wb");
    if (!f) return;
    int n = (int)s.size();
    int dataBytes = n * 2;
    auto w32 = [&](int v) { std::fwrite(&v, 4, 1, f); };
    auto w16 = [&](short v) { std::fwrite(&v, 2, 1, f); };
    std::fwrite("RIFF", 1, 4, f); w32(36 + dataBytes); std::fwrite("WAVEfmt ", 1, 8, f);
    w32(16); w16(1); w16(2); w32(sr); w32(sr * 4); w16(4); w16(16);
    std::fwrite("data", 1, 4, f); w32(dataBytes);
    for (float x : s) w16((short)std::lround(std::fmax(-1.f, std::fmin(1.f, x)) * 32767.f));
    std::fclose(f);
}

int main(int argc, char** argv) {
    std::string out = argc > 1 ? argv[1] : ".";
    const int sr = 48000, block = 256;
    PresetBank bank;
    bank.build(out + "/presets_tmp");
    int failures = 0;
    double totalCpu = 0, worstCpu = 0;
    for (int pi = 0; pi < kNumFactory; pi++) {
        static Synth s;
        s.init((float)sr);
        s.patchA = bank.patches[pi];
        s.patchB = bank.patches[(pi + 7) % kNumFactory];
        s.morph = 0.f;
        std::vector<float> buf;
        float tmp[block * 2];
        const int chord[] = {48, 55, 60, 63, 67, 70, 72, 75};
        int total = sr * 5;
        double secs = 0;
        bool nan = false;
        for (int t = 0; t < total; t += block) {
            if (t == 0) for (int k = 0; k < 8; k++) s.noteOn(chord[k], 0.8f, 1 + k);   // MPE: one channel per note
            float sec = (float)t / sr;
            for (int k = 0; k < 8; k++) {
                s.channelPressure(1 + k, 0.5f + 0.5f * std::sin(sec * 3.f + k));
                s.pitchBend(1 + k, (k == 0 ? 0.02f : 0.f) * std::sin(sec * 5.f));
            }
            if (t >= sr * 3 && t < sr * 3 + block) for (int k = 0; k < 8; k++) s.noteOff(chord[k], 1 + k);
            if (t >= sr * 1) s.morph = std::fmin(1.f, (float)(t - sr) / sr);   // crossfade in second 1-2
            auto a = std::chrono::high_resolution_clock::now();
            s.render(tmp, block);
            secs += std::chrono::duration<double>(std::chrono::high_resolution_clock::now() - a).count();
            for (float x : tmp) { if (!std::isfinite(x)) nan = true; buf.push_back(x); }
        }
        float peak = 0, rms = 0;
        for (float x : buf) { peak = std::fmax(peak, std::fabs(x)); rms += x * x; }
        rms = std::sqrt(rms / buf.size());
        double cpu = secs / 5.0 * 100.0;
        totalCpu += cpu;
        worstCpu = std::max(worstCpu, cpu);
        bool bad = nan || peak < 0.01f || rms < 0.002f;
        if (bad) failures++;
        std::printf("%-18s peak %.3f rms %.3f cpu %.1f%%%s\n", bank.patches[pi].name, peak, rms, cpu,
                    nan ? "  NAN!" : (bad ? "  SILENT?" : ""));
        std::string fn = bank.patches[pi].name;
        for (char& c : fn) if (!isalnum((unsigned char)c)) c = '_';
        writeWav(out + "/" + fn + ".wav", buf, sr);
    }
    std::printf("cpu on this PC (8 voices + fx): avg %.1f%%, worst %.1f%%, failures %d\n",
                totalCpu / kNumFactory, worstCpu, failures);
    return failures ? 1 : 0;
}
