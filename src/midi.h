// MIDI input with MPE support (tested layout: Expressive E Osmose in MPE mode).
//  Linux (the TrimUI): reads the kernel's raw MIDI devices (/dev/snd/midiC*D*), so no
//  ALSA library is needed. Windows (desktop testing): WinMM, first input port.
//
// MPE lower zone: channel 1 is the master channel (global bend / mod wheel / sustain),
// channels 2..16 each carry one note with its own pitch bend (per-note bend, range set
// by MPE BEND), channel pressure (per-note pressure) and CC74 (slide). Polyphonic key
// pressure (0xA0) is accepted too. With MPE off every channel acts like channel 1.
// MIDI clock (0xF8) sets the tempo for the S+H; CC16/CC48 (14-bit) moves the crossfader.
//
// PC bridge (Linux): Dek8 also listens on TCP 127.0.0.1:BRIDGE_PORT for a raw MIDI byte
// stream. The PC runs dek8-bridge, which forwards a Windows MIDI port over the USB cable
// with `adb forward`, so a DAW can play Dek8 even though the Brick's kernel has no USB-MIDI
// gadget. Both inputs are active at the same time.
#pragma once
#include <SDL.h>
#include <atomic>
#include <string>
#include <thread>

class Synth;

// The Brick's one USB-C port is either a USB *device* (what the stock firmware uses: ADB,
// so the Mac bridge works, and charging) or a USB *host* that powers and reads a
// USB-MIDI cable or keyboard. Switches the Allwinner OTG port the same way the firmware's
// usb_host.sh / usb_device.sh do. Does nothing off the device.
void setUsbPortHost(bool host);

// Turns a raw MIDI byte stream (running status, interleaved realtime) into messages.
struct MidiParser {
    unsigned char runStatus = 0, data[2] = {};
    int need = 0, have = 0;
    bool inSysex = false;
    template <class Msg, class Rt>
    void feed(const unsigned char* buf, long n, Msg&& onMsg, Rt&& onRealtime) {
        for (long i = 0; i < n; i++) {
            unsigned char b = buf[i];
            if (b >= 0xF8) { onRealtime(b); continue; }    // realtime can interleave anywhere
            if (b & 0x80) {
                inSysex = (b == 0xF0);
                if (b >= 0xF0) { runStatus = 0; continue; } // sysex/common: ignore
                runStatus = b;
                have = 0;
                int t = b & 0xF0;
                need = (t == 0xC0 || t == 0xD0) ? 1 : 2;
                continue;
            }
            if (!runStatus || inSysex) continue;
            data[have++] = b;
            if (have == need) {
                onMsg(runStatus, data[0], need > 1 ? data[1] : 0);
                have = 0;
            }
        }
    }
    void reset() { runStatus = 0; have = need = 0; inSysex = false; }
};

class MidiIn {
public:
    static constexpr int BRIDGE_PORT = 7008;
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
    std::thread th, bridgeTh;
    std::atomic<bool> running{false};
    std::atomic<int> connected{0};
    std::atomic<int> bridgeConnected{0};
    std::atomic<int> morphRaw{-1};
    int morphMsb = 0;
    char devName[64] = {};
    void* winHandle = nullptr;
    void run();
    void runBridge();
};
