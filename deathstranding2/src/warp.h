#pragma once
// Stage 2 of docs/how-it-works.md: run Frame Warp on the game's own resources with a
// FAKE camera (a slow yaw swing), to prove the whole path. At each frame's present it
// builds a command list of its own, warps the HUD-less colour with the game's depth,
// puts the game's UI back on top and replaces the back buffer with the result. On any
// failure it leaves the game's picture alone.
#include <reshade.hpp>
#include <string>
#include "latewarp.h"
#include "slhook.h"

namespace warp {
struct Settings {
    bool enabled = false;
    float degrees = 3.0f;       // fake yaw swing, either side
    float period = 4.0f;        // seconds for one swing
    bool use_backbuffer = false; // give the runtime the real back buffer so the HUD stays where it is
    bool use_ui = true;         // and the UI colour+alpha tag
    bool repeat = true;         // on frame generation's extra presents show the last warp again (only our texture and the back buffer are touched)
};
struct Stats { uint64_t frames = 0, ok = 0, failed = 0, skipped = 0, repeated = 0; std::string status = "off"; };
// Call once per present (reshade_present). Cheap when disabled.
void run(reshade::api::effect_runtime *runtime, Latewarp &latewarp, const slhook::Snapshot &sl, const Settings &settings);
Stats stats();
// The loader forwards every list ReShade learns of; the one made here is noticed by a flag and its inner (native) list kept.
void on_init_command_list(reshade::api::command_list *cmd);
// Waits for the GPU and releases everything made here. Call before the Latewarp is destroyed.
void release(reshade::api::effect_runtime *runtime);
}
