// MIDI input with MPE support (tested layout: Expressive E Osmose in MPE mode).
//  Linux (the TrimUI): reads the kernel's raw MIDI devices (/dev/snd/midiC*D*), so no
//  ALSA library is needed. Windows (desktop testing): WinMM, first input port.
//
// MPE lower zone: channel 1 is the master channel (global bend / mod wheel / sustain),
// channels 2..16 each carry one note with its own pitch bend (per-note bend, range set
// by MPE BEND), channel pressure (per-note pressure) and CC74 (slide). Polyphonic key
// pressure (0xA0) is accepted too. With MPE off every channel acts like channel 1.
// MIDI clock (0xF8) sets the tempo for the S+H; CC16/CC48 (14-bit) moves the crossfader.
#pragma once
#include <SDL.h>
#include <atomic>
#include <string>
#include <thread>

class Synth;

class MidiIn {
public:
    void start(Synth* s, SDL_AudioDeviceID dev);
    void stop();
    std::string status() const;
    // called by the UI each frame; true if the crossfader CC moved since the last call
    bool takeMorph(float& value);
    void handle(unsigned char status, unsigned char d1, unsigned char d2);
    void handleRealtime(unsigned char b);

    int morphCc = 16;        // MSB controller for the crossfader (LSB = morphCc + 32)

private:
    Synth* synth = nullptr;
    SDL_AudioDeviceID dev = 0;
    std::thread th;
    std::atomic<bool> running{false};
    std::atomic<int> connected{0};
    std::atomic<int> morphRaw{-1};
    int morphMsb = 0;
    char devName[64] = {};
    void* winHandle = nullptr;
    void run();
};
