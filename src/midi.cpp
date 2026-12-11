#include "midi.h"
#include "synth.h"
#include <cstdio>
#include <cstring>
#include <cerrno>

#ifdef __linux__
#include <fcntl.h>
#include <poll.h>
#include <unistd.h>
#include <glob.h>
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <arpa/inet.h>
#include <sys/socket.h>
#endif
#ifdef _WIN32
#include <windows.h>
#include <mmsystem.h>
#endif

static std::atomic<int> g_usbHost{0};

void setUsbPortHost(bool host) {
    g_usbHost = host ? 1 : 0;
#ifdef __linux__
    const std::string base = "/sys/devices/platform/soc/usbc0/";
    // reading usb_host / usb_device is what switches the role on this kernel
    auto trigger = [&](const char* f) {
        if (FILE* fp = std::fopen((base + f).c_str(), "r")) {
            char b[64];
            size_t n = std::fread(b, 1, sizeof b, fp);
            (void)n;
            std::fclose(fp);
        }
    };
    auto put = [&](const char* f, const char* v) {
        if (FILE* fp = std::fopen((base + f).c_str(), "w")) { std::fputs(v, fp); std::fclose(fp); }
    };
    if (host) { trigger("usb_host"); put("axp_5v", "1"); }   // 5 V out powers the cable
    else      { put("axp_5v", "0"); trigger("usb_device"); }
    std::fprintf(stderr, "usb port: %s\n", host ? "host (keyboard)" : "device (computer)");
#endif
}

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
    bridgeTh = std::thread([this] { runBridge(); });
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
    if (bridgeTh.joinable()) bridgeTh.join();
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
    if (connected && bridgeConnected) return std::string("MIDI IN: ") + devName + " + USB BRIDGE" + mode;
    if (connected) return std::string("MIDI IN: ") + devName + mode;
    if (bridgeConnected) return std::string("MIDI IN: USB BRIDGE (COMPUTER)") + mode;
#ifdef __linux__
    if (g_usbHost) return "MIDI IN: NONE - PLUG THE OSMOSE CABLE INTO THE BRICK";
    return "MIDI IN: NONE - START BRIDGE (OSMOSE: USB PORT=KEYBOARD)";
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
    MidiParser parser;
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
            parser.reset();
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
        parser.feed(buf, (long)n,
            [this](unsigned char s, unsigned char a, unsigned char b) { handle(s, a, b); },
            [this](unsigned char b) { handleRealtime(b); });
    }
    if (fd >= 0) close(fd);
#endif
}

// PC bridge: accepts one TCP client at a time on 127.0.0.1:BRIDGE_PORT and treats what it
// sends as a raw MIDI byte stream. The Mac reaches this port through `adb forward` over the
// USB cable (adbd on the Brick connects to 127.0.0.1 on our side).
void MidiIn::runBridge() {
#ifdef __linux__
    int ls = -1;
    while (running && ls < 0) {
        ls = socket(AF_INET, SOCK_STREAM, 0);
        if (ls < 0) { SDL_Delay(1000); continue; }
        int one = 1;
        setsockopt(ls, SOL_SOCKET, SO_REUSEADDR, &one, sizeof one);
        sockaddr_in a{};
        a.sin_family = AF_INET;
        a.sin_port = htons(BRIDGE_PORT);
        a.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
        if (bind(ls, (sockaddr*)&a, sizeof a) < 0 || listen(ls, 1) < 0) {
            std::fprintf(stderr, "midi bridge: cannot listen on port %d\n", BRIDGE_PORT);
            close(ls); ls = -1; SDL_Delay(2000);
        }
    }
    if (ls < 0) return;
    std::fprintf(stderr, "midi bridge: listening on 127.0.0.1:%d\n", BRIDGE_PORT);

    int cs = -1;
    MidiParser parser;
    while (running) {
        if (cs < 0) {
            pollfd p{ls, POLLIN, 0};
            if (poll(&p, 1, 200) <= 0) continue;
            cs = accept(ls, nullptr, nullptr);
            if (cs < 0) continue;
            int one = 1;
            setsockopt(cs, IPPROTO_TCP, TCP_NODELAY, &one, sizeof one);
            // greeting: lets the bridge tell a live Dek8 apart from an adb forward to nothing
            const char hello[] = "DEK8\n";
            if (send(cs, hello, sizeof hello - 1, MSG_NOSIGNAL) < 0) { close(cs); cs = -1; continue; }
            parser.reset();
            bridgeConnected = 1;
            std::fprintf(stderr, "midi bridge: connected\n");
        }
        pollfd p{cs, POLLIN, 0};
        int r = poll(&p, 1, 200);
        if (r == 0 || (r < 0 && errno == EINTR)) continue;
        unsigned char buf[512];
        ssize_t n = r > 0 ? recv(cs, buf, sizeof buf, 0) : -1;
        if (n <= 0) {
            close(cs); cs = -1; bridgeConnected = 0;
            SDL_LockAudioDevice(dev);
            synth->allNotesOff();                 // don't leave notes hanging if the cable is pulled
            SDL_UnlockAudioDevice(dev);
            std::fprintf(stderr, "midi bridge: disconnected\n");
            continue;
        }
        parser.feed(buf, (long)n,
            [this](unsigned char s, unsigned char a, unsigned char b) { handle(s, a, b); },
            [this](unsigned char b) { handleRealtime(b); });
    }
    if (cs >= 0) close(cs);
    close(ls);
#endif
}
