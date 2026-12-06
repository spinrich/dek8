// Factory presets, user preset slots and the patch file format.
#pragma once
#include "params.h"
#include <string>
#include <vector>

constexpr int kNumFactory = 20;
constexpr int kNumUser = 20;
constexpr int kNumPresets = kNumFactory + kNumUser;

// Slider shape helpers (also used by the UI's "shape" action on a bank).
enum Shape { SH_SAW, SH_RAMP, SH_TRI, SH_SINE, SH_SQUARE, SH_PULSE, SH_RANDOM, SH_FLAT, SH_COUNT };
extern const char* const kShapeNames[SH_COUNT];
void applyShape(Patch& p, int bank, int shape, unsigned seed = 1);

struct PresetBank {
    // [0, kNumFactory) factory, then kNumUser user slots (stored as user01.dek8 ...)
    std::vector<Patch> patches;
    std::vector<bool> isUser, isEmpty;
    std::string userDir;

    void build(const std::string& dir);
    bool saveUser(int slot, const Patch& p);   // slot 0..kNumUser-1
    bool clearUser(int slot);
    int find(const char* name) const;
    static bool isFactoryName(const char* name);
};

bool savePatchFile(const Patch& p, const std::string& path);
bool loadPatchFile(Patch& p, const std::string& path);
