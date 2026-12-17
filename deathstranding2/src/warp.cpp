// See warp.h.
#include "warp.h"
#include <d3d12.h>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <mutex>
#include <vector>

using namespace reshade::api;

namespace warp {
namespace {
// Diagnostics: a crash inside the warp is logged (module and offset of each frame) before the game dies.
thread_local bool t_inside = false;
unsigned g_logged_frames = 0;
void crumb(const char *text) { if (g_logged_frames < 6) logf("[warp] %s", text); }
LONG CALLBACK crash_logger(EXCEPTION_POINTERS *e) {
    const DWORD code = e->ExceptionRecord->ExceptionCode;
    if (!t_inside || (code != EXCEPTION_ACCESS_VIOLATION && code != EXCEPTION_ILLEGAL_INSTRUCTION && code != EXCEPTION_STACK_OVERFLOW && code != EXCEPTION_INT_DIVIDE_BY_ZERO)) return EXCEPTION_CONTINUE_SEARCH;
    void *frames[24]; const USHORT n = RtlCaptureStackBackTrace(0, 24, frames, nullptr);
    logf("[warp] CRASH code 0x%08lx at %p (access %llu address %p)", code, e->ExceptionRecord->ExceptionAddress,
         (unsigned long long)(e->ExceptionRecord->NumberParameters ? e->ExceptionRecord->ExceptionInformation[0] : 0),
         e->ExceptionRecord->NumberParameters > 1 ? (void *)e->ExceptionRecord->ExceptionInformation[1] : nullptr);
    for (USHORT i = 0; i < n; ++i) {
        HMODULE m = nullptr; char name[MAX_PATH] = "?";
        if (GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, (LPCSTR)frames[i], &m)) GetModuleFileNameA(m, name, MAX_PATH);
        const char *base = strrchr(name, '\\');
        logf("[warp]   %2u %p %s+0x%llx", i, frames[i], base ? base + 1 : name, (unsigned long long)((char *)frames[i] - (char *)m));
    }
    return EXCEPTION_CONTINUE_SEARCH;
}
void *g_veh = nullptr;
constexpr uint32_t kFrames = 3;       // command allocators in flight
std::mutex g_mutex;
Stats g_stats;
ID3D12Device *g_device = nullptr;
ID3D12CommandQueue *g_queue = nullptr;
ID3D12CommandAllocator *g_alloc[kFrames]{};
ID3D12GraphicsCommandList *g_list = nullptr;   // made through the game's device: a wrapper, which takes the wrapped descriptor heaps NGX binds
ID3D12CommandList *g_inner = nullptr;           // the native list inside it: what the native queue is given
bool g_have_last = false;                       // g_out holds a good warp
thread_local bool t_making = false;
ID3D12Fence *g_fence = nullptr;
HANDLE g_event = nullptr;
uint64_t g_fence_value = 0, g_alloc_value[kFrames]{};
uint32_t g_slot = 0;
ID3D12Resource *g_out = nullptr;
uint32_t g_out_w = 0, g_out_h = 0;
DXGI_FORMAT g_out_format = DXGI_FORMAT_UNKNOWN;
uint64_t g_last_constants = 0;
unsigned g_consecutive_failures = 0;

void set_status(const char *text) { const std::lock_guard lock(g_mutex); g_stats.status = text; }
void wait_for(uint64_t value) {
    if (g_fence && g_fence->GetCompletedValue() < value) {
        g_fence->SetEventOnCompletion(value, g_event);
        WaitForSingleObject(g_event, 3000);
    }
}
bool ensure_objects(ID3D12Device *device, ID3D12CommandQueue *queue) {
    if (g_device && (g_device != device || g_queue != queue)) return false;   // a different device: do nothing
    if (g_list) return true;
    g_device = device; g_queue = queue;
    for (auto &a : g_alloc) if (FAILED(device->CreateCommandAllocator(D3D12_COMMAND_LIST_TYPE_DIRECT, IID_PPV_ARGS(&a)))) return false;
    t_making = true;
    const HRESULT made = device->CreateCommandList(0, D3D12_COMMAND_LIST_TYPE_DIRECT, g_alloc[0], nullptr, IID_PPV_ARGS(&g_list));
    t_making = false;
    if (FAILED(made)) return false;
    g_list->Close();
    if (!g_inner) g_inner = g_list;   // ReShade did not wrap it
    logf("[warp] command list made through the game's device %p; native list %p %s", (void *)device, (void *)g_inner, g_inner == static_cast<ID3D12CommandList *>(g_list) ? "(same: not wrapped)" : "(inside the wrapper)");
    if (FAILED(device->CreateFence(0, D3D12_FENCE_FLAG_NONE, IID_PPV_ARGS(&g_fence)))) return false;
    g_event = CreateEventW(nullptr, FALSE, FALSE, nullptr);
    return g_event != nullptr;
}
bool ensure_output(ID3D12Device *device, uint32_t w, uint32_t h, DXGI_FORMAT format) {
    if (g_out && g_out_w == w && g_out_h == h && g_out_format == format) return true;
    wait_for(g_fence_value);
    if (g_out) { g_out->Release(); g_out = nullptr; }
    D3D12_HEAP_PROPERTIES heap{}; heap.Type = D3D12_HEAP_TYPE_DEFAULT;
    D3D12_RESOURCE_DESC desc{};
    desc.Dimension = D3D12_RESOURCE_DIMENSION_TEXTURE2D; desc.Width = w; desc.Height = h; desc.DepthOrArraySize = 1; desc.MipLevels = 1;
    desc.Format = format; desc.SampleDesc.Count = 1; desc.Flags = D3D12_RESOURCE_FLAG_ALLOW_UNORDERED_ACCESS;
    if (FAILED(device->CreateCommittedResource(&heap, D3D12_HEAP_FLAG_NONE, &desc, D3D12_RESOURCE_STATE_UNORDERED_ACCESS, nullptr, IID_PPV_ARGS(&g_out)))) return false;
    g_out_w = w; g_out_h = h; g_out_format = format;
    return true;
}
D3D12_RESOURCE_BARRIER transition(ID3D12Resource *r, uint32_t before, uint32_t after) {
    D3D12_RESOURCE_BARRIER b{};
    b.Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
    b.Transition.pResource = r; b.Transition.StateBefore = static_cast<D3D12_RESOURCE_STATES>(before);
    b.Transition.StateAfter = static_cast<D3D12_RESOURCE_STATES>(after); b.Transition.Subresource = D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES;
    return b;
}
// Row-vector, row-major, as the runtime wants: clip = world * worldToView * viewToClip. The camera looks down -Z
// in view space (right-handed), so view z = -(forward).
void world_to_view(const float pos[3], const float right[3], const float up[3], const float fwd[3], float m[16]) {
    auto dot = [](const float a[3], const float b[3]) { return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]; };
    const float cols[3][3] = {{right[0], right[1], right[2]}, {up[0], up[1], up[2]}, {-fwd[0], -fwd[1], -fwd[2]}};
    for (int r = 0; r < 3; ++r) { for (int c = 0; c < 3; ++c) m[r * 4 + c] = cols[c][r]; m[r * 4 + 3] = 0; }
    m[12] = -dot(pos, right); m[13] = -dot(pos, up); m[14] = dot(pos, fwd); m[15] = 1;
}
}

void install_crash_logger() { if (!g_veh) g_veh = AddVectoredExceptionHandler(1, crash_logger); }
void remove_crash_logger() { if (g_veh) { RemoveVectoredExceptionHandler(g_veh); g_veh = nullptr; } }

void on_init_command_list(command_list *cmd) { if (t_making) g_inner = reinterpret_cast<ID3D12CommandList *>(cmd->get_native()); }

Stats stats() { const std::lock_guard lock(g_mutex); return g_stats; }

// An extra present of frame generation: the last warped picture again, so that the warped and the game's pictures
// do not take turns on screen. Only our output texture and the back buffer are touched.
void repeat_last(effect_runtime *runtime) {
    auto *queue = reinterpret_cast<ID3D12CommandQueue *>(runtime->get_command_queue()->get_native());
    auto *back = reinterpret_cast<ID3D12Resource *>(runtime->get_current_back_buffer().handle);
    if (!g_list || !g_out || !back) return;
    const auto bd = back->GetDesc(), od = g_out->GetDesc();
    if (bd.Width != od.Width || bd.Height != od.Height || bd.Format != od.Format) return;
    wait_for(g_alloc_value[g_slot]);
    g_alloc[g_slot]->Reset();
    g_list->Reset(g_alloc[g_slot], nullptr);
    constexpr uint32_t kPresent = 0, kCopyDest = 0x400, kCopySource = 0x800, kUav = 0x8;
    const D3D12_RESOURCE_BARRIER to[2] = {transition(back, kPresent, kCopyDest), transition(g_out, kUav, kCopySource)};
    g_list->ResourceBarrier(2, to);
    g_list->CopyResource(back, g_out);
    const D3D12_RESOURCE_BARRIER from[2] = {transition(back, kCopyDest, kPresent), transition(g_out, kCopySource, kUav)};
    g_list->ResourceBarrier(2, from);
    g_list->Close();
    ID3D12CommandList *lists[] = {g_inner};
    queue->ExecuteCommandLists(1, lists);
    queue->Signal(g_fence, ++g_fence_value);
    g_alloc_value[g_slot] = g_fence_value;
    g_slot = (g_slot + 1) % kFrames;
    const std::lock_guard lock(g_mutex);
    ++g_stats.repeated;
}

void run(effect_runtime *runtime, Latewarp &latewarp, const slhook::Snapshot &sl, const Settings &settings) {
    if (!settings.enabled) { if (g_stats.status != "off") set_status("off"); return; }
    {
        const std::lock_guard lock(g_mutex);
        ++g_stats.frames;
    }
    if (!latewarp.ready()) return set_status("start NGX first (Frame Warp runtime section)");
    if (g_consecutive_failures >= 5) return set_status("stopped after 5 failures in a row; untick and tick the box to retry");
    if (!sl.camera.valid) return set_status("no camera from Streamline yet");
    // Streamline states are the states the resources are in when the game's frame generation runs at present;
    // that is also when this runs. Do it once per rendered frame: the extra presents of frame generation come
    // after the game has moved on.
    if (sl.constants_calls == g_last_constants) {
        { const std::lock_guard lock(g_mutex); ++g_stats.skipped; }
        if (settings.repeat && g_have_last) repeat_last(runtime);
        return;
    }
    g_last_constants = sl.constants_calls;

    const slhook::Tag *hudless = nullptr, *depth = nullptr, *ui = nullptr;
    for (const auto &t : sl.tags) { if (t.type == 2) hudless = &t; else if (t.type == 0) depth = &t; else if (t.type == 23) ui = &t; }
    if (!hudless || !depth || !hudless->native || !depth->native) return set_status("HUD-less colour or depth tag missing");

    auto *device = reinterpret_cast<ID3D12Device *>(slhook::game_device());
    if (!device) return set_status("the game has not evaluated DLSS yet: no device known");
    auto *queue = reinterpret_cast<ID3D12CommandQueue *>(runtime->get_command_queue()->get_native());
    auto *back = reinterpret_cast<ID3D12Resource *>(runtime->get_current_back_buffer().handle);
    auto *color = reinterpret_cast<ID3D12Resource *>(hudless->native);
    auto *depth_res = reinterpret_cast<ID3D12Resource *>(depth->native);
    auto *ui_res = (settings.use_ui && ui && ui->native) ? reinterpret_cast<ID3D12Resource *>(ui->native) : nullptr;
    const auto back_desc = back->GetDesc(), color_desc = color->GetDesc(), depth_desc = depth_res->GetDesc();
    if (back_desc.Width != color_desc.Width || back_desc.Height != color_desc.Height) return set_status("HUD-less colour is not back buffer size");
    if (!ensure_objects(device, queue)) return set_status("could not create the command list");
    if (!ensure_output(device, static_cast<uint32_t>(color_desc.Width), color_desc.Height, back_desc.Format)) return set_status("could not create the output texture");

    // The allocator for this slot must be finished before it is reset.
    wait_for(g_alloc_value[g_slot]);
    g_alloc[g_slot]->Reset();
    g_list->Reset(g_alloc[g_slot], nullptr);

    constexpr uint32_t kSrv = 0x40, kPresent = 0, kCopyDest = 0x400, kCopySource = 0x800, kUav = 0x8;
    std::vector<D3D12_RESOURCE_BARRIER> in;
    auto to_srv = [&](ID3D12Resource *r, uint32_t from) { if (from != kSrv) in.push_back(transition(r, from, kSrv)); };
    to_srv(color, hudless->state);
    to_srv(depth_res, depth->state);
    if (ui_res) to_srv(ui_res, ui->state);
    if (settings.use_backbuffer) to_srv(back, kPresent);
    if (!in.empty()) g_list->ResourceBarrier(static_cast<UINT>(in.size()), in.data());

    // The fake camera: the game's own camera, turned about its up axis by a slow swing.
    const auto &c = sl.camera;
    const float angle = settings.degrees * 0.01745329252f * std::sin(static_cast<float>(GetTickCount64() % 3600000) * 0.001f * 6.2831853f / settings.period);
    const float s = std::sin(angle), k = std::cos(angle);
    float fwd2[3], right2[3];
    for (int i = 0; i < 3; ++i) { fwd2[i] = k * c.fwd[i] + s * c.right[i]; right2[i] = k * c.right[i] - s * c.fwd[i]; }
    float rendered[16], target[16];
    world_to_view(c.pos, c.right, c.up, c.fwd, rendered);
    world_to_view(c.pos, right2, c.up, fwd2, target);

    WarpInputs w;
    w.hudless = color; w.depth = depth_res; w.backbuffer = settings.use_backbuffer ? back : nullptr; w.uiColorAlpha = ui_res; w.output = g_out;
    w.width = static_cast<uint32_t>(color_desc.Width); w.height = color_desc.Height;
    w.depthWidth = static_cast<uint32_t>(depth_desc.Width); w.depthHeight = depth_desc.Height;
    w.depthInverted = c.depthInverted != 0;
    w.renderedWorldToView = rendered; w.renderedViewToClip = c.viewToClip; w.targetWorldToView = target; w.targetViewToClip = c.viewToClip;
    install_crash_logger();
    t_inside = true;
    if (g_logged_frames < 6) logf("[warp] evaluating: color %p %ux%u fmt %u state 0x%x | depth %p %llux%u fmt %u state 0x%x | ui %p | back %p fmt %u | out %p", (void *)color, w.width, w.height, (unsigned)color_desc.Format, hudless->state, (void *)depth_res, (unsigned long long)depth_desc.Width, depth_desc.Height, (unsigned)depth_desc.Format, depth->state, (void *)ui_res, (void *)back, (unsigned)back_desc.Format, (void *)g_out);
    const bool ok = latewarp.evaluate(g_list, w, false);
    t_inside = false;
    crumb(ok ? "evaluate returned ok" : "evaluate returned failure");

    // Put every resource back where the game left it, whatever happened.
    std::vector<D3D12_RESOURCE_BARRIER> out;
    auto restore = [&](ID3D12Resource *r, uint32_t to) { if (to != kSrv) out.push_back(transition(r, kSrv, to)); };
    restore(color, hudless->state);
    restore(depth_res, depth->state);
    if (ui_res) restore(ui_res, ui->state);
    if (settings.use_backbuffer) out.push_back(transition(back, kSrv, ok ? kCopyDest : kPresent));
    if (ok) {
        if (!settings.use_backbuffer) out.push_back(transition(back, kPresent, kCopyDest));
        out.push_back(transition(g_out, kUav, kCopySource));
    }
    if (!out.empty()) g_list->ResourceBarrier(static_cast<UINT>(out.size()), out.data());
    if (ok) {
        g_list->CopyResource(back, g_out);
        const D3D12_RESOURCE_BARRIER after[2] = {transition(back, kCopyDest, kPresent), transition(g_out, kCopySource, kUav)};
        g_list->ResourceBarrier(2, after);
    }
    g_list->Close();
    crumb("recorded, executing");
    ID3D12CommandList *lists[] = {g_inner};
    queue->ExecuteCommandLists(1, lists);
    queue->Signal(g_fence, ++g_fence_value);
    g_alloc_value[g_slot] = g_fence_value;
    g_slot = (g_slot + 1) % kFrames;

    ++g_logged_frames;
    const std::lock_guard lock(g_mutex);
    g_have_last = ok;
    if (ok) { ++g_stats.ok; g_consecutive_failures = 0; g_stats.status = "warping with the fake camera"; }
    else { ++g_stats.failed; ++g_consecutive_failures; g_stats.status = "evaluate failed: " + latewarp.status(); }
}

void release(effect_runtime *) {
    remove_crash_logger(); g_logged_frames = 0;
    wait_for(g_fence_value);
    if (g_out) { g_out->Release(); g_out = nullptr; }
    if (g_list) { g_list->Release(); g_list = nullptr; }
    g_inner = nullptr;
    for (auto &a : g_alloc) if (a) { a->Release(); a = nullptr; }
    if (g_fence) { g_fence->Release(); g_fence = nullptr; }
    if (g_event) { CloseHandle(g_event); g_event = nullptr; }
    g_device = nullptr; g_queue = nullptr; g_fence_value = 0; g_out_w = g_out_h = 0; g_last_constants = 0; g_consecutive_failures = 0;
    for (auto &v : g_alloc_value) v = 0;
}
}
