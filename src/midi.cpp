#include "midi.h"
#include "synth.h"
#include <cstdio>
#include <cstring>

#ifdef __linux__
#include <fcntl.h>
#include <poll.h>
#include <unistd.h>
#include <glob.h>
#endif
#ifdef _WIN32
#include <windows.h>
#include <mmsystem.h>
#endif

#ifdef _WIN32
static void CALLBACK winMidiProc(HMIDIIN, UINT msg, DWORD_PTR inst, DWORD_PTR p1, DWORD_PTR) {
    if (msg != MIM_DATA) return;
    MidiIn* m = reinterpret_cast<MidiIn*>(inst);
    unsigned char st = (unsigned char)(p1 & 0xFF);
    if (st >= 0xF8) { m->handleRealtime(st); return; }
    if (st < 0x80 || st >= 0xF0) return;
    m->handle(st, (unsigned char)((p1 >> 8) & 0x7F), (unsigned char)((p1 >> 16) & 0x7F));
}
#endif

void MidiIn::start(Synth* s, SDL_AudioDeviceID d) {
    synth = s;
    dev = d;
#ifdef __linux__
    running = true;
    th = std::thread([this] { run(); });
#elif defined(_WIN32)
    if (midiInGetNumDevs() > 0) {
        HMIDIIN h = nullptr;
        if (midiInOpen(&h, 0, (DWORD_PTR)winMidiProc, (DWORD_PTR)this, CALLBACK_FUNCTION) == MMSYSERR_NOERROR) {
            MIDIINCAPSA caps;
            if (midiInGetDevCapsA(0, &caps, sizeof caps) == MMSYSERR_NOERROR)
                std::snprintf(devName, sizeof devName, "%s", caps.szPname);
            midiInStart(h);
            winHandle = h;
            connected = 1;
        }
    }
#endif
}

void MidiIn::stop() {
    running = false;
    if (th.joinable()) th.join();
#ifdef _WIN32
    if (winHandle) {
        HMIDIIN h = (HMIDIIN)winHandle;
        midiInStop(h); midiInReset(h); midiInClose(h);
        winHandle = nullptr;
    }
#endif
}

std::string MidiIn::status() const {
    std::string mode = synth && synth->mpe ? " (MPE)" : "";
    if (connected) return std::string("MIDI IN: ") + devName + mode;
#ifdef __linux__
    return "MIDI IN: NONE - PLUG IN THE OSMOSE (USB)";
#elif defined(_WIN32)
    return "MIDI IN: NO WINDOWS MIDI INPUT FOUND";
#else
    return "MIDI IN: NOT SUPPORTED ON THIS PLATFORM";
#endif
}

bool MidiIn::takeMorph(float& value) {
    int r = morphRaw.exchange(-1);
    if (r < 0) return false;
    value = r / 16383.f;
    return true;
}

void MidiIn::handleRealtime(unsigned char b) {
    if (b != 0xF8 && b != 0xFA) return;
    SDL_LockAudioDevice(dev);
    if (b == 0xF8) synth->clockTick(); else synth->clockStart();
    SDL_UnlockAudioDevice(dev);
}

void MidiIn::handle(unsigned char st, unsigned char d1, unsigned char d2) {
    int type = st & 0xF0, ch = st & 0x0F;
    if (type == 0xB0 && (d1 == morphCc || d1 == morphCc + 32)) {
        // crossfader: 14-bit if the sender pairs MSB+LSB, else 7-bit
        if (d1 == morphCc) { morphMsb = d2; morphRaw = d2 << 7 | (d2 ? 0x7F * d2 / 127 : 0); }
        else morphRaw = morphMsb << 7 | d2;
        return;
    }
    SDL_LockAudioDevice(dev);
    switch (type) {
        case 0x90: if (d2 > 0) { synth->noteOn(d1, d2 / 127.f, ch); break; } /* fallthrough */
        case 0x80: synth->noteOff(d1, ch); break;
        case 0xA0: synth->polyPressure(ch, d1, d2 / 127.f); break;
        case 0xB0:
            if (d1 == 1) synth->setModWheel(d2 / 127.f);
            else if (d1 == 64) synth->sustain(d2 >= 64);
            else if (d1 == 74) synth->slide(ch, d2 / 127.f);
            else if (d1 == 120 || d1 == 123) synth->allNotesOff();
            break;
        case 0xD0: synth->channelPressure(ch, d1 / 127.f); break;
        case 0xE0: synth->pitchBend(ch, ((d2 << 7 | d1) - 8192) / 8192.f); break;
        default: break;
    }
    SDL_UnlockAudioDevice(dev);
}

void MidiIn::run() {
#ifdef __linux__
    int fd = -1;
    unsigned char runStatus = 0, data[2];
    int need = 0, have = 0;
    while (running) {
        if (fd < 0) {
            glob_t gl;
            if (glob("/dev/snd/midiC*D*", 0, nullptr, &gl) == 0) {
                for (size_t i = 0; i < gl.gl_pathc && fd < 0; i++) {
                    fd = open(gl.gl_pathv[i], O_RDONLY | O_NONBLOCK);
                    if (fd >= 0) std::snprintf(devName, sizeof devName, "%s", gl.gl_pathv[i] + 9);
                }
            }
            globfree(&gl);
            if (fd < 0) { SDL_Delay(1000); continue; }
            connected = 1;
        }
        pollfd p{fd, POLLIN, 0};
        int r = poll(&p, 1, 100);
        if (r < 0 || (p.revents & (POLLERR | POLLHUP | POLLNVAL))) {
            close(fd); fd = -1; connected = 0; continue;
        }
        if (r == 0) continue;
        unsigned char buf[512];
        ssize_t n = read(fd, buf, sizeof buf);
        if (n <= 0) { if (n == 0) { close(fd); fd = -1; connected = 0; } continue; }
        for (ssize_t i = 0; i < n; i++) {
            unsigned char b = buf[i];
            if (b >= 0xF8) { handleRealtime(b); continue; }   // realtime can interleave anywhere
            if (b & 0x80) {
                if (b >= 0xF0) { runStatus = 0; continue; }   // sysex/common: ignore
                runStatus = b;
                have = 0;
                int t = b & 0xF0;
                need = (t == 0xC0 || t == 0xD0) ? 1 : 2;
                continue;
            }
            if (!runStatus) continue;
            data[have++] = b;
            if (have == need) {
                handle(runStatus, data[0], need > 1 ? data[1] : 0);
                have = 0;
            }
        }
    }
    if (fd >= 0) close(fd);
#endif
}
