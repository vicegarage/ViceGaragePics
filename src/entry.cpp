#include "entry.h"
#include <cstddef>
#include <cstdio>
#include <cstring>
#include "host.h"
#include "vise.h"

namespace entry {
namespace {

HMODULE g_module = nullptr;

void off(const vise_host_api_v1* api, const char* why) {  // before host::take, or when it said no
    if (!api || api->size < offsetof(vise_host_api_v1, register_tick) || !api->log) return;
    char line[200];
    snprintf(line, sizeof(line), "%s: off: %s", mod.name, why);
    api->log(api->ctx, VISE_LOG_WARN, {line, strlen(line)});
}

}  // namespace

HMODULE module() { return g_module; }

}  // namespace entry

using namespace entry;

VISE_PLUGIN_ENTRY(const vise_host_api_v1* api, vise_plugin_info_v1* info) {
    if (!info) return VISE_ERR_INVALID_ARG;
    info->size = sizeof(*info);
    info->abi_major = 1, info->abi_minor = 6;  // the oldest VISE interface that has all the host layer uses
    info->name = {mod.name, strlen(mod.name)}, info->version = {mod.version, strlen(mod.version)}, info->author = {mod.name, strlen(mod.name)};
    if (host::taken()) {
        off(api, "it is running already");
        return VISE_ERR_ALREADY_REGISTERED;
    }
    if (const char* why = host::take(api)) {
        off(api, why);
        return VISE_ERR_NOT_SUPPORTED;
    }
    const char* why = mod.start();
    if (!why && !host::script(mod.script)) why = "VISE gave it no script";
    if (why) {
        off(api, why);
        mod.stop();
        host::unhook();
        host::drop();
        return VISE_ERR_UNAVAILABLE;
    }
    return VISE_OK;
}

VISE_PLUGIN_SHUTDOWN(const vise_host_api_v1*) {
    mod.stop();
    host::drop();
}

BOOL APIENTRY DllMain(HMODULE module, DWORD reason, LPVOID) {
    if (reason == DLL_PROCESS_ATTACH) g_module = module;
    return TRUE;
}
