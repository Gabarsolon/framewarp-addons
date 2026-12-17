#pragma once
// Watches the game's own Streamline calls: which resources it tags (depth, HUD-less
// colour, motion vectors, DLSS output) and the camera constants it hands DLSS every
// frame. Both are what Frame Warp needs. Nothing is changed: the hooks record the
// arguments and call straight through. Installed after a core starts and removed in
// its stop, so a hot swap replaces them.
#include <cstdint>
#include <string>
#include <vector>

namespace slhook {
struct Tag { uint32_t type = 0, lifecycle = 0, width = 0, height = 0, format = 0, state = 0; uint64_t native = 0; };
struct Camera {
    bool valid = false;
    float viewToClip[16]{}, clipToView[16]{}, clipToPrevClip[16]{};
    float pos[3]{}, up[3]{}, right[3]{}, fwd[3]{};
    float jitter[2]{}, mvecScale[2]{};
    float nearZ = 0, farZ = 0, fov = 0, aspect = 0;
    int depthInverted = -1, reset = -1;
    uint32_t structVersion = 0;
};
struct Snapshot {
    std::vector<Tag> tags;      // the latest tag of each type
    Camera camera;
    uint64_t tag_calls = 0, constants_calls = 0, frames = 0;
};
bool install(std::string &error);   // false: sl.interposer.dll not loaded or a hook failed
void remove();
bool installed();
Snapshot snapshot();
const char *tag_name(uint32_t type);
// The device as the game has it (ReShade's wrapper of the native one, Streamline's of that), learnt from the command
// list of the game's first slEvaluateFeature. Not AddRef'd for the caller; valid until remove(). Null before then.
void *game_device();
}
