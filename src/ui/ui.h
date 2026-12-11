// Front panel: pages of controls navigated with a D-pad / sticks (or mouse on desktop).
#pragma once
#include <SDL.h>
#include <map>
#include <string>
#include <vector>
#include "gfx.h"
#include "skin.h"
#include "../synth.h"
#include "../presets.h"

enum Btn {
    B_UP, B_DOWN, B_LEFT, B_RIGHT, B_A, B_B, B_X, B_Y, B_L1, B_R1, B_L2, B_R2,
    B_SELECT, B_START, B_MENU, B_L3, B_R3, B_COUNT
};

enum Page { P_OSC, P_FILTER, P_ENV, P_LFO, P_MATRIX, P_VOICES, P_FX1, P_FX2, P_PRESETS, NUM_PAGES };

enum CtrlType {
    C_KNOB, C_ENUM, C_RADIO, C_TOGGLE, C_SLIDER, C_OCTAVE, C_MODSRC, C_MODDST, C_MODAMT,
    C_BUTTON, C_PRESET, C_MORPH, C_TARGET, C_SKIN, C_SCALE, C_ROOT, C_FXSLOT, C_NAME,
    C_SAVESLOT, C_FXFROM, C_MPE, C_USB
};

enum Action { A_SAVE, A_INIT, A_COPY_AB, A_COPY_BA, A_SWAP, A_RANDOM, A_SHAPE_A, A_SHAPE_B, A_CLEAR_SLOT };

struct Ctrl {
    CtrlType type;
    int x, y, w, h;     // bounds (used for focus box, hit-testing and navigation)
    int a = 0, b = 0;   // param id / bank / slot / action / preset index / radio value
    const char* label = "";
    int r = 0;          // knob radius
    int cx() const { return x + w / 2; }
    int cy() const { return y + h / 2; }
};

class Ui {
public:
    bool init(SDL_Renderer* r, Synth* s, SDL_AudioDeviceID dev, PresetBank* bank, const std::string& settingsPath);
    void shutdown();

    void button(Btn b, bool down);
    void axes(float lx, float ly, float rx, float ry);
    void mouseDown(int x, int y);
    void mouseUp();
    void mouseMove(int x, int y);
    void wheel(int dy);
    void setMorphFromMidi(float v);

    void update(float dt);
    void draw();

    void loadSettings();
    void saveSettings();
    void setCpu(float c) { cpu = c; }
    void setMidiStatus(const std::string& s) { midiStatus = s; }
    void toast(const std::string& msg) { toastMsg = msg; toastT = 2.5f; }
    void setView(int pg, int sk) {
        if (pg >= 0 && pg < NUM_PAGES) page = pg;
        if (sk >= 0 && sk < kNumSkins) skin = sk;
    }
    int morphCc = 16;
    int usbHost = 0;           // USB PORT: 0 = COMPUTER (device, for the Mac bridge), 1 = KEYBOARD (host)
    bool quitRequested = false;

private:
    Gfx g;
    Synth* synth = nullptr;
    SDL_AudioDeviceID dev = 0;
    PresetBank* bank = nullptr;
    std::string settingsPath;

    int skin = 0;
    int page = P_OSC;
    int focus[NUM_PAGES] = {};
    bool grabbed = false;
    bool keysMode = false;
    int target = 0;            // 0 edit A, 1 edit B
    int presetA = 0, presetB = 1;
    int saveSlot = 0;
    int nameCursor = 0;
    int confirmIdx = -1;
    float confirmT = 0.f;
    std::vector<Ctrl> ctrls;

    // input state
    bool held[B_COUNT] = {};
    float repeatT[B_COUNT] = {};
    float lx = 0, ly = 0, rx = 0, ry = 0;
    float contAccum = 0.f;
    bool mouseHeld = false;
    int mouseLastY = 0;
    int auditionNote = -1;
    int menuPresses = 0;
    float menuT = 0.f;

    // keys mode
    int scale = 0, root = 0, keysOct = 4;
    bool latch = false, chordMode = false;
    std::vector<int> btnNotes[B_COUNT];
    std::vector<int> latched;
    int shapeIdx[2] = {0, 0};

    float cpu = 0.f;
    std::string midiStatus = "MIDI: NONE";
    std::string toastMsg;
    float toastT = 0.f;
    float time = 0.f;
    float shHist[256] = {};
    int shHistPos = 0;

    // skin sprites (rebuilt when the skin changes)
    int builtSkin = -1;
    SDL_Texture* panelTex = nullptr;
    SDL_Texture* overlayTex = nullptr;
    SDL_Texture* glowTex = nullptr;
    SDL_Texture* capTex = nullptr;
    SDL_Texture* screwTex = nullptr;
    SDL_Texture* faderTex = nullptr;
    std::map<int, SDL_Texture*> knobTex;
    void buildSkin();
    void freeSkin();
    SDL_Texture* knobSprite(int r);

    const Skin& S() const { return kSkins[skin]; }
    bool neon() const { return kSkins[skin].style == ST_NEON; }
    Patch& T() { return target ? synth->patchB : synth->patchA; }
    Patch& P(int param) {   // effects are edited on the patch they're taken from
        if (param >= FX_FIRST && param <= FX_LAST) return synth->fxFrom ? synth->patchB : synth->patchA;
        return T();
    }
    void lock() { if (dev) SDL_LockAudioDevice(dev); }
    void unlock() { if (dev) SDL_UnlockAudioDevice(dev); }

    // controls
    void build();
    void buildOsc();
    void buildFilter();
    void buildEnv();
    void buildLfo();
    void buildMatrix();
    void buildVoices();
    void buildFx1();
    void buildFx2();
    void buildPresets();
    void knob(int param, int cx, int cy, int r = 26);
    void enumBox(int param, int x, int y, int w = 150, int h = 40);
    void radio(int param, int value, int x, int y, int w, int h, const char* label);
    void toggle(int param, int x, int y, int w = 130, int h = 36);
    void addButton(int action, int x, int y, int w, int h, const char* label);

    Ctrl* focused();
    void navigate(int dir);
    void adjust(const Ctrl& c, float steps, bool fine);
    void adjustCont(const Ctrl& c, float amount);
    void activate(const Ctrl& c);
    void resetCtrl(const Ctrl& c);
    float norm(const Ctrl& c);
    std::string valueText(const Ctrl& c);
    std::string labelText(const Ctrl& c);
    void doAction(int a);
    void loadPreset(int idx, int slot);
    void saveToSlot(int slot);
    void setFxSlot(int slot, int fx);
    void handlePress(Btn b);
    void keysPress(Btn b, bool down);
    void releaseAllKeys();
    void noteOn(int n, float v);
    void noteOff(int n);

    // drawing
    void drawBackground();
    void drawPanel(int x, int y, int w, int h, const char* title, bool bankB = false);
    void drawScreen(int x, int y, int w, int h);
    void drawHeader();
    void drawFooter();
    void drawCtrl(const Ctrl& c, bool foc);
    void drawKnob(const Ctrl& c, bool foc);
    void drawSlider(const Ctrl& c, bool foc);
    void drawOctave(const Ctrl& c, bool foc);
    void drawBox(const Ctrl& c, bool foc, const std::string& txt);
    void drawButtonCtrl(const Ctrl& c, bool foc, const std::string& txt, bool lit, bool ledOnly = false);
    void drawLed(int cx, int cy, int size, SDL_Color c, float bright);
    void drawFocus(int x, int y, int w, int h);
    void drawPageDecor();
    void drawBankScale(int x, int y, int w, int h);
    void drawFilterGraph(int x, int y, int w, int h);
    void drawEnvGraph(int x, int y, int w, int h, int base, float live);
    void drawLfoGraph(int x, int y, int w, int h, int k, float live);
    void drawShGraph(int x, int y, int w, int h);
    void drawStereoField(int x, int y, int w, int h);
    void drawScope(int x, int y, int w, int h);
    void drawTube(int x, int y, int w, int h);
    void drawBattery(int x, int y, int w, int h);
    void drawKeysOverlay();
    void drawGlowText(int x, int y, const std::string& s, float scale, SDL_Color c, Align al = AL_LEFT);
};
