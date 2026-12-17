#pragma once
// The boundary between the loader (stable, needs a game restart to change) and the
// core (hot-swappable). Changing anything here means both are rebuilt and the
// game is restarted. Everything that must survive a core swap lives in Host.
#include <imgui.h>
#include <reshade.hpp>
#include <atomic>
#include <cstdint>
#include <mutex>
#include <unordered_map>

namespace ds2fw {
// CPU data only. No D3D calls and no calls into a core while the mutex is held.
struct Metadata {
    std::mutex mutex;
    std::unordered_map<uint64_t, reshade::api::resource_desc> resources; // every live resource, by handle
};
struct Persistent {
    std::atomic<uint64_t> frame{0};
    bool hotkeys = true;
};
struct Host {
    HMODULE owner, reshade;
    const wchar_t *dir;                       // folder of the add-on
    const imgui_function_table *imgui;
    Metadata *metadata;
    Persistent *settings;
    reshade::api::device *device;             // the live D3D12 device, null before init_device
};
template <reshade::addon_event Event>
using Callback = typename reshade::addon_event_traits<Event>::decl;
constexpr uint32_t kVersion = 2;
// Every callback except start and stop may be null: the loader then skips it.
struct Core {
    uint32_t version, size;
    bool (*start)(const Host *);              // CPU state only; GPU objects are made lazily
    void (*stop)();                           // release everything the core made, NGX included
    Callback<reshade::addon_event::init_device> init_device; // only for a device made after the core started
    Callback<reshade::addon_event::destroy_device> destroy_device;
    Callback<reshade::addon_event::init_command_list> init_command_list; // the inner (native) list of a list the core makes through the game's device
    Callback<reshade::addon_event::draw> draw;
    Callback<reshade::addon_event::draw_indexed> draw_indexed;
    Callback<reshade::addon_event::dispatch> dispatch;
    Callback<reshade::addon_event::draw_or_dispatch_indirect> indirect;
    Callback<reshade::addon_event::bind_render_targets_and_depth_stencil> bind_targets;
    Callback<reshade::addon_event::reshade_present> present;
    void (*overlay)(reshade::api::effect_runtime *);
};
using GetCore = const Core *(*)(uint32_t, uint32_t);
}
