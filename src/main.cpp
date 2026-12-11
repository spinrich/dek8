// Dek8: polyphonic Double-Deka-style synthesizer for the TrimUI Brick Pro (and desktop).
#define SDL_MAIN_HANDLED
#include <SDL.h>
#include <atomic>
#include <algorithm>
#include <cstdio>
#include <cstring>
#include <cstdlib>
#include <string>
#include "synth.h"
#include "presets.h"
#include "midi.h"
#include "ui/ui.h"

#if defined(__SSE__) || defined(_M_X64) || defined(__x86_64__)
#include <xmmintrin.h>
#endif

static Synth g_synth;
static std::atomic<float> g_cpu{0.f};
static float g_sr = 48000.f;

static void enableFlushToZero() {
#if defined(__aarch64__)
    uint64_t fpcr;
    asm volatile("mrs %0, fpcr" : "=r"(fpcr));
    asm volatile("msr fpcr, %0" ::"r"(fpcr | (1ull << 24)));
#elif defined(__SSE__) || defined(_M_X64) || defined(__x86_64__)
    _mm_setcsr(_mm_getcsr() | 0x8040);
#endif
}

static void SDLCALL audioCallback(void*, Uint8* stream, int len) {
    static thread_local bool ftz = false;
    if (!ftz) { enableFlushToZero(); ftz = true; }
    Uint64 t0 = SDL_GetPerformanceCounter();
    int frames = len / (int)(sizeof(float) * 2);
    g_synth.render(reinterpret_cast<float*>(stream), frames);
    double used = (double)(SDL_GetPerformanceCounter() - t0) / SDL_GetPerformanceFrequency();
    double avail = frames / g_sr;
    float load = (float)(used / avail);
    float prev = g_cpu.load();
    g_cpu.store(prev + (load - prev) * 0.05f);
}

// Default mapping for the TrimUI pad if SDL does not already know it. Override by
// writing an SDL mapping body (everything after "name,") into controller.ini.
static const char* kDefaultPadMapping =
    "a:b1,b:b0,x:b3,y:b2,back:b6,start:b7,guide:b8,leftshoulder:b4,rightshoulder:b5,"
    "dpup:h0.1,dpright:h0.2,dpdown:h0.4,dpleft:h0.8,leftx:a0,lefty:a1,rightx:a3,righty:a4,"
    "lefttrigger:a2,righttrigger:a5,leftstick:b9,rightstick:b10";

static std::string readFile(const std::string& path) {
    FILE* f = std::fopen(path.c_str(), "r");
    if (!f) return "";
    std::string s;
    char buf[512];
    while (std::fgets(buf, sizeof buf, f)) s += buf;
    std::fclose(f);
    while (!s.empty() && (s.back() == '\n' || s.back() == '\r' || s.back() == ' ')) s.pop_back();
    return s;
}

static SDL_GameController* openPad(const std::string& base, bool debug) {
    SDL_GameControllerAddMappingsFromFile((base + "gamecontrollerdb.txt").c_str());
    for (int i = 0; i < SDL_NumJoysticks(); i++) {
        if (!SDL_IsGameController(i)) {
            char guid[64];
            SDL_JoystickGetGUIDString(SDL_JoystickGetDeviceGUID(i), guid, sizeof guid);
            const char* nm = SDL_JoystickNameForIndex(i);
            std::string body = readFile(base + "controller.ini");
            if (body.empty()) body = kDefaultPadMapping;
            std::string mapping = std::string(guid) + "," + (nm ? nm : "Pad") + "," + body;
            SDL_GameControllerAddMapping(mapping.c_str());
            if (debug) std::printf("added mapping: %s\n", mapping.c_str());
        }
        if (SDL_IsGameController(i)) {
            SDL_GameController* c = SDL_GameControllerOpen(i);
            if (c) {
                std::printf("controller: %s\n", SDL_GameControllerName(c));
                return c;
            }
        }
    }
    return nullptr;
}

static int padButton(Uint8 b) {
    switch (b) {
        case SDL_CONTROLLER_BUTTON_A: return B_A;
        case SDL_CONTROLLER_BUTTON_B: return B_B;
        case SDL_CONTROLLER_BUTTON_X: return B_X;
        case SDL_CONTROLLER_BUTTON_Y: return B_Y;
        case SDL_CONTROLLER_BUTTON_DPAD_UP: return B_UP;
        case SDL_CONTROLLER_BUTTON_DPAD_DOWN: return B_DOWN;
        case SDL_CONTROLLER_BUTTON_DPAD_LEFT: return B_LEFT;
        case SDL_CONTROLLER_BUTTON_DPAD_RIGHT: return B_RIGHT;
        case SDL_CONTROLLER_BUTTON_LEFTSHOULDER: return B_L1;
        case SDL_CONTROLLER_BUTTON_RIGHTSHOULDER: return B_R1;
        case SDL_CONTROLLER_BUTTON_BACK: return B_SELECT;
        case SDL_CONTROLLER_BUTTON_START: return B_START;
        case SDL_CONTROLLER_BUTTON_GUIDE: return B_MENU;
        case SDL_CONTROLLER_BUTTON_LEFTSTICK: return B_L3;
        case SDL_CONTROLLER_BUTTON_RIGHTSTICK: return B_R3;
        default: return -1;
    }
}

static int keyButton(SDL_Keycode k) {
    switch (k) {
        case SDLK_UP: return B_UP;
        case SDLK_DOWN: return B_DOWN;
        case SDLK_LEFT: return B_LEFT;
        case SDLK_RIGHT: return B_RIGHT;
        case SDLK_x: return B_A;
        case SDLK_z: return B_B;
        case SDLK_s: return B_X;
        case SDLK_a: return B_Y;
        case SDLK_q: return B_L1;
        case SDLK_w: return B_R1;
        case SDLK_1: return B_L2;
        case SDLK_2: return B_R2;
        case SDLK_BACKSPACE: case SDLK_RSHIFT: return B_SELECT;
        case SDLK_RETURN: return B_START;
        case SDLK_ESCAPE: return B_MENU;
        case SDLK_l: return B_L3;
        default: return -1;
    }
}

int main(int argc, char** argv) {
    SDL_SetMainReady();
    bool fullscreen = false, inputDebug = false;
    const char* shotPath = nullptr;   // --screenshot file.bmp: render a few frames, save, exit
    int viewPage = -1, viewSkin = -1;
#ifdef DEKA_DEVICE
    fullscreen = true;
    int fps = 30, bufferFrames = 512;
#else
    int fps = 60, bufferFrames = 256;
#endif
    for (int i = 1; i < argc; i++) {
        if (!std::strcmp(argv[i], "--fullscreen")) fullscreen = true;
        else if (!std::strcmp(argv[i], "--windowed")) fullscreen = false;
        else if (!std::strcmp(argv[i], "--input-debug")) inputDebug = true;
        else if (!std::strcmp(argv[i], "--fps") && i + 1 < argc) fps = std::atoi(argv[++i]);
        else if (!std::strcmp(argv[i], "--buffer") && i + 1 < argc) bufferFrames = std::atoi(argv[++i]);
        else if (!std::strcmp(argv[i], "--screenshot") && i + 1 < argc) shotPath = argv[++i];
        else if (!std::strcmp(argv[i], "--page") && i + 1 < argc) viewPage = std::atoi(argv[++i]);
        else if (!std::strcmp(argv[i], "--skin") && i + 1 < argc) viewSkin = std::atoi(argv[++i]);
    }
    if (fps < 10) fps = 10;

    if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_AUDIO | SDL_INIT_JOYSTICK | SDL_INIT_GAMECONTROLLER) != 0) {
        std::fprintf(stderr, "SDL_Init: %s\n", SDL_GetError());
        return 1;
    }
    char* bp = SDL_GetBasePath();
    std::string base = bp ? bp : "./";
    SDL_free(bp);

    SDL_SetHint(SDL_HINT_RENDER_SCALE_QUALITY, "0");
    Uint32 wflags = SDL_WINDOW_SHOWN | (fullscreen ? SDL_WINDOW_FULLSCREEN_DESKTOP : SDL_WINDOW_RESIZABLE);
    SDL_Window* win = SDL_CreateWindow("Dek8", SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED, 1024, 768, wflags);
    if (!win) { std::fprintf(stderr, "window: %s\n", SDL_GetError()); return 1; }
    SDL_Renderer* ren = SDL_CreateRenderer(win, -1, SDL_RENDERER_ACCELERATED);
    if (!ren) ren = SDL_CreateRenderer(win, -1, SDL_RENDERER_SOFTWARE);
    if (!ren) { std::fprintf(stderr, "renderer: %s\n", SDL_GetError()); return 1; }
    SDL_RenderSetLogicalSize(ren, 1024, 768);
    if (fullscreen) SDL_ShowCursor(SDL_DISABLE);

    // audio
    SDL_AudioSpec want{}, have{};
    want.freq = 48000;
    want.format = AUDIO_F32SYS;
    want.channels = 2;
    want.samples = (Uint16)bufferFrames;
    want.callback = audioCallback;
    SDL_AudioDeviceID dev = SDL_OpenAudioDevice(nullptr, 0, &want, &have, SDL_AUDIO_ALLOW_FREQUENCY_CHANGE);
    if (!dev) std::fprintf(stderr, "audio: %s (continuing silent)\n", SDL_GetError());
    g_sr = dev ? (float)have.freq : 48000.f;
    g_synth.init(g_sr);
    std::printf("audio: %d Hz, %d frames\n", have.freq, have.samples);

    PresetBank bank;
    bank.build(base + "presets");

    Ui ui;
    if (!ui.init(ren, &g_synth, dev, &bank, base + "dek8.ini")) {
        std::fprintf(stderr, "ui init failed: %s\n", SDL_GetError());
        return 1;
    }
    ui.setView(viewPage, viewSkin);
    if (shotPath) {   // play a chord so the live displays have something to show
        SDL_LockAudioDevice(dev);
        for (int n : {48, 55, 60, 63, 67}) g_synth.noteOn(n, 0.8f, 0);
        SDL_UnlockAudioDevice(dev);
    }
    int frameCount = 0;
    if (dev) SDL_PauseAudioDevice(dev, 0);

    MidiIn midi;
    midi.morphCc = ui.morphCc;
    if (dev) midi.start(&g_synth, dev);

    SDL_GameController* pad = openPad(base, inputDebug);
    float axes[4] = {0, 0, 0, 0};
    bool trig[2] = {false, false};

    Uint64 last = SDL_GetPerformanceCounter();
    const double frameTime = 1.0 / fps;
    bool running = true;
    while (running) {
        SDL_Event e;
        while (SDL_PollEvent(&e)) {
            switch (e.type) {
                case SDL_QUIT: running = false; break;
                case SDL_CONTROLLERDEVICEADDED:
                    if (!pad) pad = openPad(base, inputDebug);
                    break;
                case SDL_CONTROLLERDEVICEREMOVED:
                    if (pad && e.cdevice.which == SDL_JoystickInstanceID(SDL_GameControllerGetJoystick(pad))) {
                        SDL_GameControllerClose(pad); pad = nullptr;
                    }
                    break;
                case SDL_CONTROLLERBUTTONDOWN: case SDL_CONTROLLERBUTTONUP: {
                    int b = padButton(e.cbutton.button);
                    if (inputDebug) std::printf("pad button %d %s\n", e.cbutton.button, e.type == SDL_CONTROLLERBUTTONDOWN ? "down" : "up");
                    if (b >= 0) ui.button((Btn)b, e.type == SDL_CONTROLLERBUTTONDOWN);
                    break;
                }
                case SDL_CONTROLLERAXISMOTION: {
                    float v = e.caxis.value / 32767.f;
                    switch (e.caxis.axis) {
                        case SDL_CONTROLLER_AXIS_LEFTX: axes[0] = v; break;
                        case SDL_CONTROLLER_AXIS_LEFTY: axes[1] = v; break;
                        case SDL_CONTROLLER_AXIS_RIGHTX: axes[2] = v; break;
                        case SDL_CONTROLLER_AXIS_RIGHTY: axes[3] = v; break;
                        case SDL_CONTROLLER_AXIS_TRIGGERLEFT: case SDL_CONTROLLER_AXIS_TRIGGERRIGHT: {
                            int t = e.caxis.axis == SDL_CONTROLLER_AXIS_TRIGGERRIGHT;
                            bool on = v > 0.5f;
                            if (on != trig[t]) { trig[t] = on; ui.button(t ? B_R2 : B_L2, on); }
                            break;
                        }
                    }
                    ui.axes(axes[0], axes[1], axes[2], axes[3]);
                    break;
                }
                case SDL_JOYBUTTONDOWN: case SDL_JOYBUTTONUP:
                    if (inputDebug) std::printf("raw joy button %d %s\n", e.jbutton.button, e.type == SDL_JOYBUTTONDOWN ? "down" : "up");
                    break;
                case SDL_JOYHATMOTION:
                    if (inputDebug) std::printf("raw joy hat %d value %d\n", e.jhat.hat, e.jhat.value);
                    break;
                case SDL_JOYAXISMOTION:
                    if (inputDebug && std::abs(e.jaxis.value) > 16000) std::printf("raw joy axis %d value %d\n", e.jaxis.axis, e.jaxis.value);
                    break;
                case SDL_KEYDOWN: case SDL_KEYUP: {
                    if (inputDebug) std::printf("key %s %s\n", SDL_GetKeyName(e.key.keysym.sym), e.type == SDL_KEYDOWN ? "down" : "up");
                    if (e.key.repeat) break;
                    int b = keyButton(e.key.keysym.sym);
                    if (b >= 0) ui.button((Btn)b, e.type == SDL_KEYDOWN);
                    break;
                }
                case SDL_MOUSEBUTTONDOWN: if (e.button.button == SDL_BUTTON_LEFT) ui.mouseDown(e.button.x, e.button.y); break;
                case SDL_MOUSEBUTTONUP: if (e.button.button == SDL_BUTTON_LEFT) ui.mouseUp(); break;
                case SDL_MOUSEMOTION: ui.mouseMove(e.motion.x, e.motion.y); break;
                case SDL_MOUSEWHEEL: ui.wheel(e.wheel.y); break;
            }
        }
        if (ui.quitRequested) running = false;

        Uint64 now = SDL_GetPerformanceCounter();
        float dt = (float)((double)(now - last) / SDL_GetPerformanceFrequency());
        last = now;
        ui.setCpu(g_cpu.load());
        ui.setMidiStatus(midi.status());
        { float mv; if (midi.takeMorph(mv)) ui.setMorphFromMidi(mv); }
        ui.update(std::min(dt, 0.1f));
        ui.draw();
        if (shotPath && ++frameCount == 20) {
            int w, h;
            SDL_GetRendererOutputSize(ren, &w, &h);
            SDL_Surface* s = SDL_CreateRGBSurfaceWithFormat(0, w, h, 32, SDL_PIXELFORMAT_ARGB8888);
            SDL_RenderReadPixels(ren, nullptr, SDL_PIXELFORMAT_ARGB8888, s->pixels, s->pitch);
            SDL_SaveBMP(s, shotPath);
            SDL_FreeSurface(s);
            running = false;
        }
        SDL_RenderPresent(ren);

        double spent = (double)(SDL_GetPerformanceCounter() - now) / SDL_GetPerformanceFrequency();
        if (spent < frameTime) SDL_Delay((Uint32)((frameTime - spent) * 1000.0));
    }

    if (!shotPath) ui.saveSettings();
    midi.stop();
    if (ui.usbHost) setUsbPortHost(false);   // give the port back to the firmware (charging, ADB)
    if (dev) SDL_CloseAudioDevice(dev);
    ui.shutdown();
    if (pad) SDL_GameControllerClose(pad);
    SDL_DestroyRenderer(ren);
    SDL_DestroyWindow(win);
    SDL_Quit();
    return 0;
}
