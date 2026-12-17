// Death Stranding 2 Frame Warp core, hot-swappable. Today it is a probe: it watches
// which depth buffers and render targets the game binds, counts the draws that
// use them, and can start NVIDIA's Frame Warp runtime (nvngx_latewarp.dll) on the
// game's device. The warp itself is not wired in yet: it needs the pre-HUD colour,
// the scene depth and the rendered and newest cameras, none of which are located.
// See docs/death-stranding-2.md for what is known and what comes next.
#define ImTextureID ImU64
#include "host.h"
#include "latewarp.h"
#include "slhook.h"
#include "warp.h"
#include <d3d12.h>
#include <dxgi1_6.h>
#include <algorithm>
#include <atomic>
#include <cstdarg>
#include <cstdio>
#include <map>
#include <memory>
#include <string>
#include <vector>

using namespace reshade::api;

namespace {
ds2fw::Host g_host;
std::mutex g_mutex;          // guards the stat maps below; never held across D3D or ImGui calls

struct Stat { uint32_t width = 0, height = 0, format = 0, binds = 0, draws = 0; bool depth = false; };
using StatMap = std::map<uint64_t, Stat>;
StatMap g_current, g_last;   // resource handle -> what the game did with it in one frame
std::map<uint64_t, uint64_t> g_bound_depth;  // command list -> depth resource now bound
std::map<uint64_t, std::vector<uint64_t>> g_bound_targets; // command list -> render targets now bound
uint64_t g_seen_frame = 0;
uint32_t g_swap_w = 0, g_swap_h = 0, g_swap_format = 0;
uint32_t g_draws = 0, g_dispatches = 0, g_last_draws = 0, g_last_dispatches = 0;
bool g_probe = true, g_freeze = false;
StatMap g_shown;               // what the overlay prints; refreshed about once a second so it does not flicker
uint64_t g_shown_frame = 0;
uint32_t g_shown_draws = 0, g_shown_dispatches = 0;
std::string g_status = "not started", g_sl_status = "not hooked yet";
// Events the loader delivered, since the core started: tells a missing event from a missing resource.
std::atomic<uint64_t> g_ev_draw{0}, g_ev_indexed{0}, g_ev_dispatch{0}, g_ev_indirect{0}, g_ev_targets{0}, g_ev_present{0};

std::unique_ptr<Latewarp> g_warp;
warp::Settings g_ws;               // stage 2 test; never saved, always starts off
bool g_warp_wanted = false;

std::wstring dir() { return g_host.dir; }
void log_line(const char *format, ...) {
    FILE *f = _wfopen((dir() + L"\\ds2fw.log").c_str(), L"a");
    if (!f) return;
    va_list args; va_start(args, format); vfprintf(f, format, args); va_end(args);
    fputc('\n', f); fclose(f);
}
const char *format_name(uint32_t f) {
    switch (static_cast<format>(f)) {
    case format::d16_unorm: return "d16";
    case format::d32_float: return "d32f";
    case format::d32_float_s8_uint: return "d32f_s8";
    case format::d24_unorm_s8_uint: return "d24_s8";
    case format::r16g16b16a16_float: return "rgba16f";
    case format::r11g11b10_float: return "r11g11b10f";
    case format::r8g8b8a8_unorm: return "rgba8";
    case format::r8g8b8a8_unorm_srgb: return "rgba8_srgb";
    case format::b8g8r8a8_unorm: return "bgra8";
    case format::r10g10b10a2_unorm: return "rgb10a2";
    case format::r32_float: return "r32f";
    case format::r32_typeless: return "r32t";
    case format::r16_float: return "r16f";
    case format::r16g16_float: return "rg16f";
    case format::r32_g8_typeless: return "r32_g8t";
    case format::r16g16_unorm: return "rg16un";
    case format::r8_unorm: return "r8";
    case format::r16_typeless: return "r16t";
    case format::r8g8_unorm: return "rg8";
    default: return nullptr;
    }
}
std::string describe(uint32_t f) {
    char text[40];
    if (const char *name = format_name(f)) return name;
    snprintf(text, sizeof text, "format %u", f);
    return text;
}
Stat make_stat(const resource_desc &desc, bool depth) {
    Stat s; s.depth = depth;
    if (desc.type == resource_type::texture_2d) { s.width = desc.texture.width; s.height = desc.texture.height; s.format = static_cast<uint32_t>(desc.texture.format); }
    return s;
}
bool lookup(uint64_t handle, resource_desc &out) {
    const std::lock_guard lock(g_host.metadata->mutex);
    const auto it = g_host.metadata->resources.find(handle);
    if (it == g_host.metadata->resources.end()) return false;
    out = it->second; return true;
}
void note(uint64_t handle, bool depth, bool bind) {
    if (!handle) return;
    resource_desc desc;
    if (!lookup(handle, desc) || desc.type != resource_type::texture_2d) return;
    const std::lock_guard lock(g_mutex);
    auto &s = g_current[handle];
    if (!s.width) s = make_stat(desc, depth);
    if (bind) ++s.binds;
}
std::vector<std::pair<uint64_t, Stat>> ranked(const StatMap &map, bool depth) {
    std::vector<std::pair<uint64_t, Stat>> out;
    for (const auto &e : map) if (e.second.depth == depth && e.second.draws) out.push_back(e);
    // Handle breaks ties so equal counts never swap places between refreshes.
    std::sort(out.begin(), out.end(), [](const auto &a, const auto &b) { return a.second.draws != b.second.draws ? a.second.draws > b.second.draws : a.first < b.first; });
    return out;
}
void write_probe() {
    std::map<uint64_t, Stat> last;
    { const std::lock_guard lock(g_mutex); last = g_last; }
    FILE *f = _wfopen((dir() + L"\\ds2fw-probe.txt").c_str(), L"w");
    if (!f) return;
    fprintf(f, "events since start: present %llu draw %llu indexed %llu dispatch %llu indirect %llu targets %llu\n", (unsigned long long)g_ev_present, (unsigned long long)g_ev_draw, (unsigned long long)g_ev_indexed, (unsigned long long)g_ev_dispatch, (unsigned long long)g_ev_indirect, (unsigned long long)g_ev_targets);
    fprintf(f, "swapchain %ux%u %s\nframe draws %u dispatches %u\n\n", g_swap_w, g_swap_h, describe(g_swap_format).c_str(), g_last_draws, g_last_dispatches);
    for (const bool depth : {true, false}) {
        fprintf(f, depth ? "depth buffers, most draws first\n" : "render targets, most draws first\n");
        for (const auto &e : ranked(last, depth))
            fprintf(f, "  %016llx %ux%u %s binds %u draws %u%s\n", static_cast<unsigned long long>(e.first), e.second.width, e.second.height,
                    describe(e.second.format).c_str(), e.second.binds, e.second.draws,
                    e.second.width == g_swap_w && e.second.height == g_swap_h ? "  (screen size)" : "");
        fputc('\n', f);
    }
    {
        const auto sl = slhook::snapshot();
        fprintf(f, "Streamline (%s): tag calls %llu, constants calls %llu\n", g_sl_status.c_str(), (unsigned long long)sl.tag_calls, (unsigned long long)sl.constants_calls);
        for (const auto &t : sl.tags)
            fprintf(f, "  tag %2u %-22s %016llx %ux%u format %u life %u state 0x%x\n", t.type, slhook::tag_name(t.type), (unsigned long long)t.native, t.width, t.height, t.format, t.lifecycle, t.state);
        const auto &c = sl.camera;
        if (c.valid) {
            fprintf(f, "  camera (struct v%u): near %g far %g fov %g aspect %g depthInverted %d reset %d jitter %g %g mvecScale %g %g\n", c.structVersion, c.nearZ, c.farZ, c.fov, c.aspect, c.depthInverted, c.reset, c.jitter[0], c.jitter[1], c.mvecScale[0], c.mvecScale[1]);
            fprintf(f, "  pos %g %g %g  fwd %g %g %g  up %g %g %g  right %g %g %g\n", c.pos[0], c.pos[1], c.pos[2], c.fwd[0], c.fwd[1], c.fwd[2], c.up[0], c.up[1], c.up[2], c.right[0], c.right[1], c.right[2]);
            fprintf(f, "  viewToClip:"); for (int i = 0; i < 16; ++i) fprintf(f, " %g", c.viewToClip[i]); fprintf(f, "\n");
        }
        fputc('\n', f);
    }
    // Every texture the size of the screen or of the render, with how it can be used. DLSS writes its
    // output as a UAV, so it never shows up as a render target above; the flags and format find it.
    {
        fprintf(f, "textures at screen size or render size (usage: R render target, D depth, S shader resource, U unordered access, C copy)\n");
        std::vector<std::pair<uint64_t, resource_desc>> all;
        {
            const std::lock_guard lock(g_host.metadata->mutex);
            for (const auto &e : g_host.metadata->resources)
                if (e.second.type == resource_type::texture_2d && g_swap_w &&
                    ((e.second.texture.width == g_swap_w && e.second.texture.height == g_swap_h) ||
                     (e.second.texture.width == g_swap_w / 2 && e.second.texture.height == g_swap_h / 2))) all.push_back(e);
        }
        for (const auto &e : all) {
            const auto u = e.second.usage;
            auto has = [&](resource_usage f) { return (u & f) != resource_usage{}; };
            fprintf(f, "  %016llx %ux%u %s %c%c%c%c%c%s\n", static_cast<unsigned long long>(e.first), e.second.texture.width, e.second.texture.height,
                    describe(static_cast<uint32_t>(e.second.texture.format)).c_str(), has(resource_usage::render_target) ? 'R' : '-',
                    has(resource_usage::depth_stencil) ? 'D' : '-', has(resource_usage::shader_resource) ? 'S' : '-',
                    has(resource_usage::unordered_access) ? 'U' : '-', (has(resource_usage::copy_source) || has(resource_usage::copy_dest)) ? 'C' : '-',
                    g_last.count(e.first) ? "  (drawn to last frame)" : "");
        }
    }
    fclose(f);
    log_line("probe written");
}
bool init_warp() {
    // NGX must be started on the device as the game has it: the wrapper that ReShade and Streamline put round the
    // native one. Its descriptor heaps are wrapped too, and a list made on the native device cannot bind them.
    auto *device = reinterpret_cast<ID3D12Device *>(slhook::game_device());
    if (!device) { g_status = "wait until the game has evaluated DLSS once (the Streamline section shows hooked)"; return false; }
    IDXGIFactory4 *factory = nullptr; IDXGIAdapter *adapter = nullptr;
    if (SUCCEEDED(CreateDXGIFactory1(IID_PPV_ARGS(&factory)))) {
        factory->EnumAdapterByLuid(device->GetAdapterLuid(), IID_PPV_ARGS(&adapter));
        factory->Release();
    }
    g_warp = std::make_unique<Latewarp>();
    const bool ok = g_warp->init(device, adapter, dir(), dir() + L"\\ds2fw_ngx");
    if (adapter) adapter->Release();
    g_status = g_warp->status();
    return ok;
}
// Proof that the runtime really works here: create the feature on a throwaway command list and queue.
bool test_create_feature() {
    if (!g_warp || !g_warp->ready() || !g_host.device) { g_status = "start NGX first"; return false; }
    auto *device = reinterpret_cast<ID3D12Device *>(slhook::game_device());
    if (!device) { g_status = "no game device yet"; return false; }
    ID3D12CommandQueue *queue = nullptr; ID3D12CommandAllocator *allocator = nullptr;
    ID3D12GraphicsCommandList *list = nullptr; ID3D12Fence *fence = nullptr;
    D3D12_COMMAND_QUEUE_DESC qd{}; qd.Type = D3D12_COMMAND_LIST_TYPE_DIRECT;
    bool ok = false;
    if (SUCCEEDED(device->CreateCommandQueue(&qd, IID_PPV_ARGS(&queue))) &&
        SUCCEEDED(device->CreateCommandAllocator(D3D12_COMMAND_LIST_TYPE_DIRECT, IID_PPV_ARGS(&allocator))) &&
        SUCCEEDED(device->CreateCommandList(0, D3D12_COMMAND_LIST_TYPE_DIRECT, allocator, nullptr, IID_PPV_ARGS(&list))) &&
        SUCCEEDED(device->CreateFence(0, D3D12_FENCE_FLAG_NONE, IID_PPV_ARGS(&fence)))) {
        ok = g_warp->createFeature(list, g_swap_w ? g_swap_w : 1920, g_swap_h ? g_swap_h : 1080);
        list->Close();
        ID3D12CommandList *lists[] = {list};
        queue->ExecuteCommandLists(1, lists);
        queue->Signal(fence, 1);
        HANDLE event = CreateEventW(nullptr, FALSE, FALSE, nullptr);
        fence->SetEventOnCompletion(1, event);
        WaitForSingleObject(event, 5000);   // the throwaway queue must finish before its objects go
        CloseHandle(event);
        g_warp->releaseFeature();
    }
    if (fence) fence->Release();
    if (list) list->Release();
    if (allocator) allocator->Release();
    if (queue) queue->Release();
    g_status = ok ? "feature creation works on this device" : g_warp->status();
    return ok;
}
bool g_test_wanted = false;
void stop_warp() {
    warp::release(nullptr);   // waits for the GPU, so the feature below is not freed under work in flight
    // Not yet driving the GPU, so nothing can be in flight. Once evaluate() records
    // work this must wait for the queue before shutdown.
    g_warp.reset();
}

bool start(const ds2fw::Host *host) {
    g_host = *host;
    imgui_function_table_instance() = host->imgui;
    g_status = "probing";
    log_line("core started");
    return true;
}
void stop() {
    stop_warp();
    slhook::remove();
    const std::lock_guard lock(g_mutex);
    g_current.clear(); g_last.clear(); g_bound_depth.clear(); g_bound_targets.clear();
    log_line("core stopped");
}
void init_device(device *) {}
void destroy_device(device *) { stop_warp(); }
void bind_targets(command_list *cmd, uint32_t count, const resource_view *rtvs, resource_view dsv) {
    ++g_ev_targets;
    if (!g_probe) return;
    auto *owner = cmd->get_device();
    const uint64_t key = cmd->get_native();
    uint64_t depth = dsv.handle ? owner->get_resource_from_view(dsv).handle : 0;
    std::vector<uint64_t> targets;
    for (uint32_t i = 0; i < count; ++i) if (rtvs[i].handle) targets.push_back(owner->get_resource_from_view(rtvs[i]).handle);
    note(depth, true, true);
    for (const auto t : targets) note(t, false, true);
    const std::lock_guard lock(g_mutex);
    g_bound_depth[key] = depth; g_bound_targets[key] = std::move(targets);
}
void count_draw(command_list *cmd) {
    if (!g_probe) return;
    const uint64_t key = cmd->get_native();
    const std::lock_guard lock(g_mutex);
    ++g_draws;
    if (const auto d = g_bound_depth.find(key); d != g_bound_depth.end() && d->second) { const auto s = g_current.find(d->second); if (s != g_current.end()) ++s->second.draws; }
    if (const auto t = g_bound_targets.find(key); t != g_bound_targets.end())
        for (const auto handle : t->second) { const auto s = g_current.find(handle); if (s != g_current.end()) ++s->second.draws; }
}
bool draw(command_list *cmd, uint32_t, uint32_t, uint32_t, uint32_t) { ++g_ev_draw; count_draw(cmd); return false; }
bool draw_indexed(command_list *cmd, uint32_t, uint32_t, uint32_t, int32_t, uint32_t) { ++g_ev_indexed; count_draw(cmd); return false; }
bool dispatch(command_list *, uint32_t, uint32_t, uint32_t) { ++g_ev_dispatch; if (g_probe) { const std::lock_guard lock(g_mutex); ++g_dispatches; } return false; }
bool indirect(command_list *cmd, indirect_command type, resource, uint64_t, uint32_t, uint32_t) {
    ++g_ev_indirect;
    if (type == indirect_command::dispatch) { if (g_probe) { const std::lock_guard lock(g_mutex); ++g_dispatches; } } else count_draw(cmd);
    return false;
}
void present(effect_runtime *runtime) {
    ++g_ev_present;
    // Hook only after the old core is gone (this runs after the swap), and retry while Streamline is not up yet.
    if (!slhook::installed() && g_ev_present % 120 == 1) { std::string error; if (!slhook::install(error)) g_sl_status = error; else g_sl_status = "hooked"; }
    if (g_ws.enabled && g_warp) warp::run(runtime, *g_warp, slhook::snapshot(), g_ws);
    const auto frame = g_host.settings->frame.load();
    if (frame == g_seen_frame) return;
    g_seen_frame = frame;
    const auto desc = runtime->get_device()->get_resource_desc(runtime->get_current_back_buffer());
    const std::lock_guard lock(g_mutex);
    // With frame generation the game presents twice per rendered frame; the second present has no draws
    // before it. Only an interval that rendered something becomes the snapshot.
    if (g_draws + g_dispatches < 100) return;
    g_swap_w = desc.texture.width; g_swap_h = desc.texture.height; g_swap_format = static_cast<uint32_t>(desc.texture.format);
    g_last = std::move(g_current); g_current.clear();
    g_last_draws = g_draws; g_last_dispatches = g_dispatches; g_draws = g_dispatches = 0;
    g_bound_depth.clear(); g_bound_targets.clear();   // command lists are re-recorded every frame
}
void overlay(effect_runtime *) {
    ImGui::Checkbox("Probe the frame (counts depth buffers and render targets)", &g_probe);
    ImGui::Text("Events since start: present %llu, draw %llu, indexed %llu, dispatch %llu, indirect %llu, targets %llu",
                (unsigned long long)g_ev_present, (unsigned long long)g_ev_draw, (unsigned long long)g_ev_indexed,
                (unsigned long long)g_ev_dispatch, (unsigned long long)g_ev_indirect, (unsigned long long)g_ev_targets);
    ImGui::Checkbox("Freeze the lists", &g_freeze);
    if (!g_freeze && (g_shown.empty() || g_seen_frame >= g_shown_frame + 60 || g_seen_frame < g_shown_frame)) {
        const std::lock_guard lock(g_mutex);
        g_shown = g_last; g_shown_frame = g_seen_frame; g_shown_draws = g_last_draws; g_shown_dispatches = g_last_dispatches;
    }
    ImGui::Text("Back buffer %ux%u %s; %u draws, %u dispatches in a frame", g_swap_w, g_swap_h, describe(g_swap_format).c_str(), g_shown_draws, g_shown_dispatches);
    const StatMap &last = g_shown;
    for (const bool depth : {true, false}) {
        ImGui::SeparatorText(depth ? "Depth buffers" : "Render targets");
        int shown = 0;
        for (const auto &e : ranked(last, depth)) {
            if (++shown > 8) break;
            ImGui::Text("%016llx  %ux%u %s  draws %u%s", static_cast<unsigned long long>(e.first), e.second.width, e.second.height,
                        describe(e.second.format).c_str(), e.second.draws, e.second.width == g_swap_w && e.second.height == g_swap_h ? "  [screen]" : "");
        }
    }
    if (ImGui::Button("Write ds2fw-probe.txt")) write_probe();
    ImGui::SeparatorText("Streamline (the game's own DLSS calls)");
    {
        const auto sl = slhook::snapshot();
        ImGui::Text("%s; tag calls %llu, constants calls %llu", g_sl_status.c_str(), (unsigned long long)sl.tag_calls, (unsigned long long)sl.constants_calls);
        for (const auto &t : sl.tags) ImGui::Text("%-22s %016llx %ux%u", slhook::tag_name(t.type), (unsigned long long)t.native, t.width, t.height);
        if (sl.camera.valid) ImGui::Text("camera: fov %.3f near %.3f far %.1f, jitter %.3f %.3f", sl.camera.fov, sl.camera.nearZ, sl.camera.farZ, sl.camera.jitter[0], sl.camera.jitter[1]);
    }
    ImGui::SeparatorText("Frame Warp runtime");
    ImGui::Text("%s", g_status.c_str());
    if (!g_warp && ImGui::Button("Start NGX and check Frame Warp support")) g_warp_wanted = true;
    if (g_warp && ImGui::Button("Shut Frame Warp down")) { stop_warp(); g_status = "shut down"; }
    if (g_warp_wanted) { g_warp_wanted = false; init_warp(); }
    if (g_warp && g_warp->ready() && ImGui::Button("Test: create the Frame Warp feature")) g_test_wanted = true;
    if (g_test_wanted) { g_test_wanted = false; test_create_feature(); }
    ImGui::SeparatorText("Stage 2 test: warp with a fake camera");
    ImGui::TextWrapped("Swings the view side to side with Frame Warp so you can see the whole path work. It replaces the picture you see; on any failure it leaves the game's picture alone.");
    if (ImGui::Checkbox("Warp with the fake camera", &g_ws.enabled) && g_ws.enabled) { warp::release(nullptr); }
    ImGui::SliderFloat("Swing (degrees each side)", &g_ws.degrees, 0.5f, 10.0f);
    ImGui::SliderFloat("Seconds per swing", &g_ws.period, 1.0f, 10.0f);
    ImGui::Checkbox("Give the runtime the UI colour and alpha (it lays the HUD over the warp)", &g_ws.use_ui);
    ImGui::Checkbox("Also give it the back buffer (only with the UI)", &g_ws.use_backbuffer);
    ImGui::Checkbox("Show the last warp again on frame generation's extra presents", &g_ws.repeat);
    { const auto st = warp::stats(); ImGui::Text("%s  (frames %llu, warped %llu, failed %llu, skipped %llu, repeated %llu)", st.status.c_str(), (unsigned long long)st.frames, (unsigned long long)st.ok, (unsigned long long)st.failed, (unsigned long long)st.skipped, (unsigned long long)st.repeated); }
    ImGui::TextWrapped("Needs nvngx_latewarp.dll next to the game. The warp is not wired into the frame yet.");
    ImGui::Separator();
    ImGui::Checkbox("Enable hotkeys", &g_host.settings->hotkeys);
}
void init_command_list(command_list *cmd) { warp::on_init_command_list(cmd); }
const ds2fw::Core g_api = {ds2fw::kVersion, sizeof(ds2fw::Core), start, stop, init_device, destroy_device, init_command_list, draw, draw_indexed, dispatch, indirect,
                           bind_targets, present, overlay};
}

void logf(const char *format, ...) {
    char text[512];
    va_list args; va_start(args, format); vsnprintf(text, sizeof text, format, args); va_end(args);
    log_line("%s", text);
}
extern "C" __declspec(dllexport) const ds2fw::Core *ds2fw_get_core_api(uint32_t version, uint32_t size) {
    return version == ds2fw::kVersion && size == sizeof(ds2fw::Core) ? &g_api : nullptr;
}
