// Death Stranding 2 Frame Warp: the stable loader. It owns the ReShade events and
// the resource table, and runs a COPY of ds2fw_core.dll so the original can be
// overwritten while the game runs. Within 30 frames of a new core appearing it
// stops the old one and starts the new one. Old copies stay mapped until exit, so
// no pointer ever lands in unmapped code.
#define ImTextureID ImU64
#include "host.h"
#include <atomic>
#include <cstdio>
#include <shared_mutex>
#include <string>

using namespace reshade::api;

namespace {
HMODULE g_module;
std::wstring g_dir;
ds2fw::Metadata g_metadata;
ds2fw::Persistent g_settings;
std::shared_mutex g_gate;   // shared: a core callback is running; unique: swapping cores
std::mutex g_reload;
std::atomic<const ds2fw::Core *> g_core_ptr{nullptr};
// The unlocked read is only a cheap "does anyone listen" check; the call itself re-reads under the gate.
const ds2fw::Core *core() { return g_core_ptr.load(std::memory_order_acquire); }
device *g_device = nullptr;
FILETIME g_stamp{};
unsigned g_attempt = 0, g_generation = 0;
thread_local bool g_inside = false;
struct Inside { Inside() { g_inside = true; } ~Inside() { g_inside = false; } };

void log(const char *text, unsigned value = 0) {
    if (FILE *f = _wfopen((g_dir + L"\\ds2fw-loader.log").c_str(), L"a")) {
        fprintf(f, "%s %u\n", text, value); fclose(f);
    }
}
bool d3d12(device *owner) { return owner->get_api() == device_api::d3d12; }
ds2fw::Host make_host() {
    return {g_module, reshade::internal::get_reshade_module_handle(), g_dir.c_str(),
            imgui_function_table_instance(), &g_metadata, &g_settings, g_device};
}
void try_load() {
    const std::unique_lock reload(g_reload, std::try_to_lock);
    if (!reload.owns_lock()) return;
    const auto source = g_dir + L"\\ds2fw_core.dll";
    WIN32_FILE_ATTRIBUTE_DATA before{}, after{};
    if (!GetFileAttributesExW(source.c_str(), GetFileExInfoStandard, &before) ||
        !CompareFileTime(&before.ftLastWriteTime, &g_stamp)) return;
    CreateDirectoryW((g_dir + L"\\ds2fw_loaded").c_str(), nullptr);
    const auto copy = g_dir + L"\\ds2fw_loaded\\core_" + std::to_wstring(GetCurrentProcessId()) +
        L"_" + std::to_wstring(++g_attempt) + L".dll";
    if (!CopyFileW(source.c_str(), copy.c_str(), FALSE)) return;
    // A copy made while the build was still writing is torn: the file must be unchanged across the copy.
    if (!GetFileAttributesExW(source.c_str(), GetFileExInfoStandard, &after) ||
        CompareFileTime(&before.ftLastWriteTime, &after.ftLastWriteTime) ||
        before.nFileSizeHigh != after.nFileSizeHigh || before.nFileSizeLow != after.nFileSizeLow) {
        DeleteFileW(copy.c_str()); return;
    }
    HMODULE module = LoadLibraryW(copy.c_str());
    if (!module) { log("Core load error", GetLastError()); g_stamp = before.ftLastWriteTime; return; }
    const auto get = reinterpret_cast<ds2fw::GetCore>(GetProcAddress(module, "ds2fw_get_core_api"));
    const auto *next = get ? get(ds2fw::kVersion, sizeof(ds2fw::Core)) : nullptr;
    if (!next || next->version != ds2fw::kVersion || next->size != sizeof(ds2fw::Core) ||
        !next->start || !next->stop) {
        FreeLibrary(module); DeleteFileW(copy.c_str()); log("Incompatible core, restart the game");
        g_stamp = before.ftLastWriteTime; return;   // do not retry the same file every 30 frames
    }
    const std::unique_lock gate(g_gate);
    const Inside inside;
    const auto host = make_host();
    // start connects CPU state only; the GPU side starts after the old core's stop.
    if (!next->start(&host)) { next->stop(); FreeLibrary(module); log("Core start failed"); g_stamp = before.ftLastWriteTime; return; }
    if (const auto *old = core()) old->stop();
    g_core_ptr.store(next, std::memory_order_release); g_stamp = before.ftLastWriteTime;
    log("Loaded core generation", ++g_generation);
}
void init_device(device *owner) {
    if (!d3d12(owner)) return;
    g_device = owner;
    try_load();
    const std::shared_lock gate(g_gate); const Inside inside;
    if (core() && core()->init_device) core()->init_device(owner);
}
void destroy_device(device *owner) {
    if (g_inside || !d3d12(owner)) return;
    {
        const std::shared_lock gate(g_gate, std::try_to_lock);
        const Inside inside;
        if (gate.owns_lock() && core() && core()->destroy_device) core()->destroy_device(owner);
    }
    if (g_device == owner) g_device = nullptr;
    const std::lock_guard lock(g_metadata.mutex); g_metadata.resources.clear();
}
void init_command_list(command_list *cmd) {
    if (!d3d12(cmd->get_device())) return;
    const std::shared_lock gate(g_gate); const Inside inside;
    if (core() && core()->init_command_list) core()->init_command_list(cmd);
}
void init_resource(device *owner, const resource_desc &desc, const subresource_data *, resource_usage, resource handle) {
    if (!d3d12(owner)) return;
    const std::lock_guard lock(g_metadata.mutex); g_metadata.resources[handle.handle] = desc;
}
void destroy_resource(device *owner, resource handle) {
    if (!d3d12(owner)) return;
    const std::lock_guard lock(g_metadata.mutex); g_metadata.resources.erase(handle.handle);
}
bool draw(command_list *cmd, uint32_t a, uint32_t b, uint32_t c, uint32_t d) {
    if (g_inside || !core() || !core()->draw) return false;
    const std::shared_lock gate(g_gate); const Inside inside;
    return core() && core()->draw && core()->draw(cmd, a, b, c, d);
}
bool draw_indexed(command_list *cmd, uint32_t a, uint32_t b, uint32_t c, int32_t d, uint32_t e) {
    if (g_inside || !core() || !core()->draw_indexed) return false;
    const std::shared_lock gate(g_gate); const Inside inside;
    return core() && core()->draw_indexed && core()->draw_indexed(cmd, a, b, c, d, e);
}
bool dispatch(command_list *cmd, uint32_t x, uint32_t y, uint32_t z) {
    if (g_inside || !core() || !core()->dispatch) return false;
    const std::shared_lock gate(g_gate); const Inside inside;
    return core() && core()->dispatch && core()->dispatch(cmd, x, y, z);
}
bool indirect(command_list *cmd, indirect_command type, resource buffer, uint64_t offset, uint32_t count, uint32_t stride) {
    if (g_inside || !core() || !core()->indirect) return false;
    const std::shared_lock gate(g_gate); const Inside inside;
    return core() && core()->indirect && core()->indirect(cmd, type, buffer, offset, count, stride);
}
void bind_targets(command_list *cmd, uint32_t count, const resource_view *rtvs, resource_view dsv) {
    if (g_inside || !core() || !core()->bind_targets) return;
    const std::shared_lock gate(g_gate); const Inside inside;
    if (core() && core()->bind_targets) core()->bind_targets(cmd, count, rtvs, dsv);
}
void present(effect_runtime *runtime) {
    if (g_inside || !d3d12(runtime->get_device())) return;
    if (++g_settings.frame % 30 == 1) try_load();
    const std::shared_lock gate(g_gate); const Inside inside;
    if (core() && core()->present) core()->present(runtime);
}
void overlay(effect_runtime *runtime) {
    if (g_inside || !d3d12(runtime->get_device())) return;
    const std::shared_lock gate(g_gate); const Inside inside;
    ImGui::Text("Core generation: %u", g_generation);
    if (core() && core()->overlay) core()->overlay(runtime);
    else ImGui::TextUnformatted("Waiting for ds2fw_core.dll next to the add-on.");
}
}
extern "C" __declspec(dllexport) const char *NAME = "DS2 Frame Warp";
extern "C" __declspec(dllexport) const char *DESCRIPTION = "Reflex 2 Frame Warp for Death Stranding 2. Hot-swappable core.";
BOOL APIENTRY DllMain(HMODULE module, DWORD reason, LPVOID) {
    if (reason == DLL_PROCESS_ATTACH) {
        if (!reshade::register_addon(module)) return FALSE;
        g_module = module;
        wchar_t path[MAX_PATH]; GetModuleFileNameW(module, path, MAX_PATH);
        g_dir = path; g_dir.resize(g_dir.find_last_of(L'\\'));
        reshade::register_event<reshade::addon_event::init_device>(init_device);
        reshade::register_event<reshade::addon_event::destroy_device>(destroy_device);
        reshade::register_event<reshade::addon_event::init_command_list>(init_command_list);
        reshade::register_event<reshade::addon_event::init_resource>(init_resource);
        reshade::register_event<reshade::addon_event::destroy_resource>(destroy_resource);
        reshade::register_event<reshade::addon_event::draw>(draw);
        reshade::register_event<reshade::addon_event::draw_indexed>(draw_indexed);
        reshade::register_event<reshade::addon_event::dispatch>(dispatch);
        reshade::register_event<reshade::addon_event::draw_or_dispatch_indirect>(indirect);
        reshade::register_event<reshade::addon_event::bind_render_targets_and_depth_stencil>(bind_targets);
        reshade::register_event<reshade::addon_event::reshade_present>(present);
        reshade::register_overlay("DS2 Frame Warp", overlay);
    } else if (reason == DLL_PROCESS_DETACH) reshade::unregister_addon(module);
    return TRUE;
}
