// Hooks of Streamline's tagging and constants calls. See slhook.h.
#include "slhook.h"
#include <windows.h>
#include <MinHook.h>
#include <d3d12.h>
#include <sl.h>
#include <sl_consts.h>
#include <sl_core_api.h>
#include <sl_core_types.h>
#include <cstring>
#include <map>
#include <mutex>

namespace slhook {
namespace {
std::mutex g_mutex;
std::map<uint32_t, Tag> g_tags;
Camera g_camera;
uint64_t g_tag_calls = 0, g_constants_calls = 0;
bool g_installed = false;

using TagForFrameFn = sl::Result(const sl::FrameToken &, const sl::ViewportHandle &, const sl::ResourceTag *, uint32_t, sl::CommandBuffer *);
using TagFn = sl::Result(const sl::ViewportHandle &, const sl::ResourceTag *, uint32_t, sl::CommandBuffer *);
using EvaluateFn = sl::Result(uint32_t, const sl::FrameToken &, const sl::BaseStructure **, uint32_t, sl::CommandBuffer *);
using ConstantsFn = sl::Result(const sl::Constants &, const sl::FrameToken &, const sl::ViewportHandle &);
TagForFrameFn *g_real_tag_for_frame = nullptr;
TagFn *g_real_tag = nullptr;
ConstantsFn *g_real_constants = nullptr;
EvaluateFn *g_real_evaluate = nullptr;
ID3D12Device *g_game_device = nullptr;

void record_tags(const sl::ResourceTag *tags, uint32_t count) {
    if (!tags) return;
    const std::lock_guard lock(g_mutex);
    ++g_tag_calls;
    for (uint32_t i = 0; i < count; ++i) {
        const auto &t = tags[i];
        Tag tag;
        tag.type = t.type; tag.lifecycle = t.lifecycle;
        tag.width = t.extent.width; tag.height = t.extent.height;
        if (t.resource) {
            tag.native = reinterpret_cast<uint64_t>(t.resource->native);
            tag.state = t.resource->state;
            if (!tag.width) { tag.width = t.resource->width; tag.height = t.resource->height; }
            tag.format = t.resource->nativeFormat;
        }
        g_tags[t.type] = tag;
    }
}
sl::Result detour_tag_for_frame(const sl::FrameToken &frame, const sl::ViewportHandle &viewport, const sl::ResourceTag *tags, uint32_t count, sl::CommandBuffer *cmd) {
    record_tags(tags, count);
    return g_real_tag_for_frame(frame, viewport, tags, count, cmd);
}
sl::Result detour_tag(const sl::ViewportHandle &viewport, const sl::ResourceTag *tags, uint32_t count, sl::CommandBuffer *cmd) {
    record_tags(tags, count);
    return g_real_tag(viewport, tags, count, cmd);
}
sl::Result detour_constants(const sl::Constants &c, const sl::FrameToken &frame, const sl::ViewportHandle &viewport) {
    {
        const std::lock_guard lock(g_mutex);
        ++g_constants_calls;
        auto &cam = g_camera;
        cam.valid = true; cam.structVersion = c.structVersion;
        memcpy(cam.viewToClip, &c.cameraViewToClip, 64);
        memcpy(cam.clipToView, &c.clipToCameraView, 64);
        memcpy(cam.clipToPrevClip, &c.clipToPrevClip, 64);
        memcpy(cam.pos, &c.cameraPos, 12); memcpy(cam.up, &c.cameraUp, 12);
        memcpy(cam.right, &c.cameraRight, 12); memcpy(cam.fwd, &c.cameraFwd, 12);
        memcpy(cam.jitter, &c.jitterOffset, 8); memcpy(cam.mvecScale, &c.mvecScale, 8);
        cam.nearZ = c.cameraNear; cam.farZ = c.cameraFar; cam.fov = c.cameraFOV; cam.aspect = c.cameraAspectRatio;
        cam.depthInverted = static_cast<int>(c.depthInverted); cam.reset = static_cast<int>(c.reset);
    }
    return g_real_constants(c, frame, viewport);
}
sl::Result detour_evaluate(uint32_t feature, const sl::FrameToken &frame, const sl::BaseStructure **inputs, uint32_t count, sl::CommandBuffer *cmd) {
    if (!g_game_device && cmd) {
        // The list the game records on belongs to the game's device, wrappers and all.
        ID3D12Device *device = nullptr;
        if (SUCCEEDED(reinterpret_cast<ID3D12GraphicsCommandList *>(cmd)->GetDevice(IID_PPV_ARGS(&device))) && device) {
            const std::lock_guard lock(g_mutex);
            if (!g_game_device) g_game_device = device; else device->Release();
        }
    }
    return g_real_evaluate(feature, frame, inputs, count, cmd);
}
bool hook(HMODULE module, const char *name, void *detour, void **original, std::string &error) {
    void *target = reinterpret_cast<void *>(GetProcAddress(module, name));
    if (!target) return true;   // an older or newer Streamline may lack it: not an error
    if (MH_CreateHook(target, detour, original) != MH_OK || MH_EnableHook(target) != MH_OK) { error = std::string("hook failed: ") + name; return false; }
    return true;
}
}

bool install(std::string &error) {
    if (g_installed) return true;
    HMODULE module = GetModuleHandleW(L"sl.interposer.dll");
    if (!module) { error = "sl.interposer.dll is not loaded"; return false; }
    const auto init = MH_Initialize();
    if (init != MH_OK && init != MH_ERROR_ALREADY_INITIALIZED) { error = "MinHook init failed"; return false; }
    bool ok = hook(module, "slSetTagForFrame", reinterpret_cast<void *>(detour_tag_for_frame), reinterpret_cast<void **>(&g_real_tag_for_frame), error) &&
              hook(module, "slSetTag", reinterpret_cast<void *>(detour_tag), reinterpret_cast<void **>(&g_real_tag), error) &&
              hook(module, "slSetConstants", reinterpret_cast<void *>(detour_constants), reinterpret_cast<void **>(&g_real_constants), error) &&
              hook(module, "slEvaluateFeature", reinterpret_cast<void *>(detour_evaluate), reinterpret_cast<void **>(&g_real_evaluate), error);
    if (!ok) { MH_DisableHook(MH_ALL_HOOKS); MH_RemoveHook(MH_ALL_HOOKS); return false; }
    g_installed = true;
    return true;
}
void remove() {
    if (!g_installed) return;
    MH_DisableHook(MH_ALL_HOOKS);
    MH_RemoveHook(MH_ALL_HOOKS);
    MH_Uninitialize();
    Sleep(50);   // let a thread that was inside a detour leave it before the code goes
    if (g_game_device) { g_game_device->Release(); g_game_device = nullptr; }
    g_installed = false;
}
bool installed() { return g_installed; }
void *game_device() { const std::lock_guard lock(g_mutex); return g_game_device; }
Snapshot snapshot() {
    const std::lock_guard lock(g_mutex);
    Snapshot s;
    for (const auto &e : g_tags) s.tags.push_back(e.second);
    s.camera = g_camera; s.tag_calls = g_tag_calls; s.constants_calls = g_constants_calls;
    return s;
}
const char *tag_name(uint32_t type) {
    switch (type) {
    case 0: return "depth"; case 1: return "motion vectors"; case 2: return "HUD-less colour";
    case 3: return "scaling input colour"; case 4: return "scaling output colour"; case 5: return "normals";
    case 13: return "exposure"; case 23: return "UI colour+alpha"; default: return "other";
    }
}
}
