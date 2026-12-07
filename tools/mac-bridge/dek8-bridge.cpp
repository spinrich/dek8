// dek8-bridge (macOS): lets a DAW on the Mac play Dek8 on the TrimUI Brick Pro over the
// USB-C cable.
//
// It creates a virtual MIDI destination called "Dek8" (pick it as the MIDI output in
// Reaper / Ableton), runs `adb forward tcp:7008 tcp:7008` so the Mac's port 7008 reaches the
// Brick through the cable, and streams the raw MIDI bytes to Dek8, which listens there.
// Reconnects by itself when the Brick or Dek8 is restarted or the cable is replugged.
//
// Build: clang++ -std=c++17 -O2 -o dek8-bridge dek8-bridge.cpp -framework CoreMIDI -framework CoreFoundation
// Run:   ./dek8-bridge [path-to-adb]
#include <CoreMIDI/CoreMIDI.h>
#include <CoreFoundation/CoreFoundation.h>
#include <arpa/inet.h>
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <sys/select.h>
#include <sys/socket.h>
#include <sys/wait.h>
#include <unistd.h>
#include <chrono>
#include <condition_variable>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

static const int PORT = 7008;

static std::mutex g_mx;
static std::condition_variable g_cv;
static std::vector<unsigned char> g_queue;
static bool g_live = false;   // only queue MIDI while Dek8 is connected

static void say(const char* msg) {
    std::printf("%s\n", msg);
    std::fflush(stdout);
}

// Result of `adb forward`: 0 ok, 1 no Brick found, 2 adb missing
static int adbForward(const std::string& adb) {
    std::string cmd = "'" + adb + "' forward tcp:" + std::to_string(PORT) + " tcp:" +
                      std::to_string(PORT) + " >/dev/null 2>&1";
    int r = std::system(cmd.c_str());
    if (r == -1) return 2;
    int code = WIFEXITED(r) ? WEXITSTATUS(r) : 1;
    if (code == 127 || code == 126) return 2;
    return code == 0 ? 0 : 1;
}

// Connect to the forwarded port and wait for Dek8's "DEK8\n" greeting.
// Returns the socket, or -1 (sets *noDek8 when adb answered but Dek8 didn't).
static int connectDek8(bool* noDek8) {
    *noDek8 = false;
    int s = socket(AF_INET, SOCK_STREAM, 0);
    if (s < 0) return -1;
    int one = 1;
    setsockopt(s, IPPROTO_TCP, TCP_NODELAY, &one, sizeof one);
    setsockopt(s, SOL_SOCKET, SO_NOSIGPIPE, &one, sizeof one);
    sockaddr_in a{};
    a.sin_family = AF_INET;
    a.sin_port = htons(PORT);
    a.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    if (connect(s, (sockaddr*)&a, sizeof a) < 0) { close(s); return -1; }

    char hello[5];
    size_t got = 0;
    auto until = std::chrono::steady_clock::now() + std::chrono::milliseconds(2000);
    while (got < sizeof hello) {
        auto left = std::chrono::duration_cast<std::chrono::microseconds>(
            until - std::chrono::steady_clock::now()).count();
        if (left <= 0) break;
        fd_set rf; FD_ZERO(&rf); FD_SET(s, &rf);
        timeval tv{(long)(left / 1000000), (int)(left % 1000000)};
        if (select(s + 1, &rf, nullptr, nullptr, &tv) <= 0) break;
        ssize_t n = recv(s, hello + got, sizeof hello - got, 0);
        if (n <= 0) break;
        got += (size_t)n;
    }
    if (got != sizeof hello || std::memcmp(hello, "DEK8\n", 5) != 0) {
        *noDek8 = true;
        close(s);
        return -1;
    }
    return s;
}

static bool sendAll(int s, const unsigned char* p, size_t n) {
    while (n) {
        ssize_t w = send(s, p, n, 0);
        if (w <= 0) return false;
        p += w; n -= (size_t)w;
    }
    return true;
}

// true if the other end has closed the connection
static bool peerClosed(int s) {
    fd_set rf; FD_ZERO(&rf); FD_SET(s, &rf);
    timeval tv{0, 0};
    if (select(s + 1, &rf, nullptr, nullptr, &tv) <= 0) return false;
    unsigned char b[64];
    ssize_t n = recv(s, b, sizeof b, 0);
    return n <= 0;
}

int main(int argc, char** argv) {
    std::string adb = argc > 1 ? argv[1] : "adb";

    MIDIClientRef client = 0;
    if (MIDIClientCreate(CFSTR("Dek8 Bridge"), nullptr, nullptr, &client) != noErr) {
        say("Could not start CoreMIDI.");
        return 1;
    }
    MIDIEndpointRef dest = 0;
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
    OSStatus st = MIDIDestinationCreateWithBlock(client, CFSTR("Dek8"), &dest,
        ^(const MIDIPacketList* list, void* srcConn) {
            std::lock_guard<std::mutex> lk(g_mx);
            if (!g_live) return;
            const MIDIPacket* p = &list->packet[0];
            for (UInt32 i = 0; i < list->numPackets; i++) {
                g_queue.insert(g_queue.end(), p->data, p->data + p->length);
                p = MIDIPacketNext(p);
            }
            g_cv.notify_one();
        });
#pragma clang diagnostic pop
    if (st != noErr) {
        say("Could not create the \"Dek8\" MIDI port.");
        return 1;
    }

    say("");
    say("Dek8 bridge is running. Leave this window open while you play.");
    say("In your DAW, send MIDI to the output called \"Dek8\".");
    say("");

    int s = -1;
    int lastMsg = -1;
    auto report = [&](int which, const char* msg) {
        if (which != lastMsg) { say(msg); lastMsg = which; }
    };

    for (;;) {
        if (s < 0) {
            int f = adbForward(adb);
            if (f == 2) {
                report(2, "ERROR: can't run adb. Put the platform-tools folder next to this program.");
            } else if (f == 1) {
                report(1, "Waiting for the Brick... (USB-C cable plugged in and Brick switched on?)");
            } else {
                bool noDek8 = false;
                s = connectDek8(&noDek8);
                if (s >= 0) {
                    { std::lock_guard<std::mutex> lk(g_mx); g_queue.clear(); g_live = true; }
                    report(0, "CONNECTED - Dek8 is listening. Play away!");
                } else {
                    report(3, "Brick found - waiting for Dek8 to be opened on it...");
                }
            }
            if (s < 0) { std::this_thread::sleep_for(std::chrono::milliseconds(1000)); continue; }
        }

        std::vector<unsigned char> out;
        {
            std::unique_lock<std::mutex> lk(g_mx);
            g_cv.wait_for(lk, std::chrono::milliseconds(250), [] { return !g_queue.empty(); });
            out.swap(g_queue);
        }
        bool ok = out.empty() ? !peerClosed(s) : sendAll(s, out.data(), out.size());
        if (!ok) {
            close(s); s = -1;
            { std::lock_guard<std::mutex> lk(g_mx); g_live = false; g_queue.clear(); }
            report(4, "Lost the connection to Dek8 - reconnecting...");
        }
    }
}
