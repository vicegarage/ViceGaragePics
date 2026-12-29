#include "host.h"
#include <windows.h>
#include <atomic>
#include <cstddef>
#include <cstdio>
#include <cstring>
#include "vise.h"

namespace host {
namespace {

// What the mod uses came with VISE's plugin interface 1.6 (its hooks). A newer VISE only adds to the end of the table.
constexpr uint16_t kMajor = 1, kMinor = 6;
constexpr uint64_t kHint = 0x56495345484E5431ull;      // VISE::_SHOW_HINT(title, body, seconds, 0, 0, 0, 0): the game's message id, 0 when turned down
constexpr uint64_t kSubtitle = 0x5649534553554231ull;  // VISE::_SHOW_SUBTITLE(text, milliseconds)
constexpr float kSeconds = 8;

std::atomic<const vise_host_api_v1*> g_api{nullptr};
uint8_t* g_base = nullptr;
uint32_t g_build = 0;
vise_handle_t g_hooks[32];
int g_hookCount = 0;
char g_why[120];

vise_str_view_t view(const char* s) { return {s, strlen(s)}; }

vise_status_t invoke(const vise_host_api_v1* a, uint64_t id, const uint64_t* args, int count, uint64_t* gave, uint64_t* second = nullptr) {
    vise_native_ctx_v1 c{};
    c.size = sizeof(c);
    for (int i = 0; i < count && c.arg_count < VISE_NATIVE_MAX_ARGS; i++) c.args[c.arg_count++] = args[i];
    const vise_status_t s = a->invoke_native(a->ctx, id, &c);
    if (gave) *gave = s == VISE_OK ? c.returns[0] : 0;
    if (second) *second = s == VISE_OK ? c.returns[1] : 0;
    return s;
}

void VISE_CALL run(void* f) { reinterpret_cast<void (*)()>(f)(); }

}  // namespace

const char* take(const vise_host_api_v1* a) {
    if (!a) return "VISE gave no interface";
    if (a->abi_major != kMajor || a->abi_minor < kMinor || a->size < offsetof(vise_host_api_v1, unregister_hook) + sizeof(a->unregister_hook)) {
        snprintf(g_why, sizeof(g_why), "this VISE is too old or too new: its plugin interface is %u.%u, and %u.%u or later is needed", a->abi_major, a->abi_minor, kMajor, kMinor);
        return g_why;
    }
    if (!a->log || !a->query_capability || !a->invoke_native || !a->target_image || !a->register_script || !a->script_wait || !a->register_hook || !a->unregister_hook)
        return "VISE's interface is incomplete";
    for (const char* c : {"natives", "fibers", "hooks"}) {
        int32_t has = 0;
        if (a->query_capability(a->ctx, view(c), &has) != VISE_OK || !has) {
            snprintf(g_why, sizeof(g_why), "VISE has no %s here", c);
            return g_why;
        }
    }
    vise_target_image_info_v1 image{};
    image.size = sizeof(image);
    if (a->target_image(a->ctx, &image) != VISE_OK || !image.base_address) return "VISE has not found the game";
    g_base = reinterpret_cast<uint8_t*>(image.base_address);
    g_build = image.coff_timestamp;
    g_api = a;
    return nullptr;
}

void drop() { g_api = nullptr, g_hookCount = 0; }
bool taken() { return g_api != nullptr; }
const vise_host_api_v1* api() { return g_api; }

uint8_t* gameBase() { return g_api ? g_base : nullptr; }
uint32_t gameBuild() { return g_build; }

void log(const char* line) {
    if (const vise_host_api_v1* a = g_api) a->log(a->ctx, VISE_LOG_INFO, view(line));
}

// Two of the game's big notices one after the other lock its phone: it opens and hears no button (B-133). So one in a session, of all our mods together:
// the first to come here makes the name and keeps it. Every later text is a line at the bottom.
static bool firstNotice() {
    char name[64];
    snprintf(name, sizeof(name), "Local\\ViceGarage.notice.%lu", GetCurrentProcessId());
    return CreateMutexA(nullptr, FALSE, name) && GetLastError() != ERROR_ALREADY_EXISTS;
}

void notify(const char* text) {
    const vise_host_api_v1* a = g_api;
    if (!a) return;
    uint32_t seconds;
    memcpy(&seconds, &kSeconds, sizeof(seconds));
    uint64_t id = 0;
    const uint64_t hint[] = {reinterpret_cast<uint64_t>("ViceGarage"), reinterpret_cast<uint64_t>(text), seconds, 0, 0, 0, 0};
    if (firstNotice() && invoke(a, kHint, hint, 7, &id) == VISE_OK && id) return;
    char line[300];
    snprintf(line, sizeof(line), "ViceGarage: %s", text);
    const uint64_t subtitle[] = {reinterpret_cast<uint64_t>(line), static_cast<uint64_t>(kSeconds * 1000)};
    invoke(a, kSubtitle, subtitle, 2, nullptr);
}

uint64_t native(uint64_t id, std::initializer_list<uint64_t> args, uint64_t* second) { return nativeN(id, args.begin(), static_cast<int>(args.size()), second); }

uint64_t nativeN(uint64_t id, const uint64_t* args, int count, uint64_t* second) {
    uint64_t gave = 0;
    if (second) *second = 0;
    if (const vise_host_api_v1* a = g_api) invoke(a, id, args, count, &gave, second);
    return gave;
}

void wait(unsigned ms) {
    if (const vise_host_api_v1* a = g_api) a->script_wait(a->ctx, ms);
}

bool script(void (*f)()) {
    const vise_host_api_v1* a = g_api;
    vise_handle_t h{};
    return a && a->register_script(a->ctx, run, reinterpret_cast<void*>(f), &h) == VISE_OK;
}

const char* hook(uint32_t rva, void* ours, void** was) {
    const vise_host_api_v1* a = g_api;
    if (!a) return "VISE is gone";
    if (g_hookCount == static_cast<int>(sizeof(g_hooks) / sizeof(g_hooks[0]))) return "too many";
    vise_hook_desc_v1 d{};
    d.size = sizeof(d), d.target_rva = rva, d.detour = ours, d.original = was;
    vise_status_t s = a->register_hook(a->ctx, &d, &g_hooks[g_hookCount]);
    // Not final: on a busy PC VISE sometimes can't stop the game's threads at once, and it does not try again itself.
    if (s == VISE_ERR_UNAVAILABLE) {
        const ULONGLONG since = GetTickCount64();
        while (s == VISE_ERR_UNAVAILABLE && GetTickCount64() - since < 3000) Sleep(20), s = a->register_hook(a->ctx, &d, &g_hooks[g_hookCount]);
        if (s == VISE_OK) {
            char line[96];
            snprintf(line, sizeof(line), "ViceGaragePics: the hook at 0x%X went in after %llu ms", rva, GetTickCount64() - since);
            log(line);
        }
    }
    if (s != VISE_OK) return vise_status_name(s);
    g_hookCount++;
    return nullptr;
}

void unhook() {
    const vise_host_api_v1* a = g_api;
    while (a && g_hookCount) a->unregister_hook(a->ctx, g_hooks[--g_hookCount]);
}

}  // namespace host
