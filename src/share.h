// The pictures for other mods' screens. ViceGarageBoats' app asks over VISE's event bus which of its boats have one (kAsk, "ids": the keys of their looks in hex),
// and gets back those that do (kHave, "ids" again). It draws them itself: they are in the game's icon set "blips", under nameOf(key). Nobody asks, nothing happens.
#pragma once
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>

#include "app.h"
#include "host.h"
#include "vise.h"

namespace share {
constexpr char kAsk[] = "vicegarage.pictures.ask", kHave[] = "vicegarage.pictures.have";
inline vise_handle_t g_sub{};

// A boat registered while the game runs: ViceGarageBoats does that itself, so the game's own call for it (main.cpp, kLinked) never comes, and the boat stayed
// without a picture until the next start (2026-12-25). Asked for here and not known to be the player's: what they own is walked through again, once for each
// such key, as the walk takes tens of milliseconds.
inline void lookForNew(uint32_t key) {
    static std::vector<uint32_t> tried;  // the event bus calls on one thread
    AcquireSRWLockShared(&cars::g_ownedLock);
    const bool unknown = cars::g_ownedKnown && std::find(cars::g_owned.begin(), cars::g_owned.end(), key) == cars::g_owned.end();
    ReleaseSRWLockShared(&cars::g_ownedLock);
    if (!unknown || std::find(tried.begin(), tried.end(), key) != tried.end()) return;
    tried.push_back(key), app::g_unknown = true;
}
inline void answer(const char* ids) {
    char out[1200] = "{\"v\":1,\"ids\":\"";
    size_t n = strlen(out);
    AcquireSRWLockShared(&app::g_lock);
    const bool there = app::g_set.at && !app::g_lost;
    for (const char* p = ids; there && *p && *p != '"' && n + 16 < sizeof(out);) {
        char* end = nullptr;
        const uint32_t key = strtoul(p, &end, 16);
        if (end == p) { p++; continue; }
        lookForNew(key);
        if (const auto at = app::g_pictures.find(key); at != app::g_pictures.end() && at->second.texture) n += snprintf(out + n, sizeof(out) - n, "%08X ", key);
        p = end;
    }
    ReleaseSRWLockShared(&app::g_lock);
    n += snprintf(out + n, sizeof(out) - n, "\"}");
    const vise_host_api_v1* a = host::api();
    if (a && a->emit_event) a->emit_event(a->ctx, {kHave, sizeof(kHave) - 1}, {out, n}, 0);
}
inline void VISE_CALL heard(void*, vise_str_view_t, vise_str_view_t payload) {
    static thread_local char in[1200];
    if (payload.len >= sizeof(in)) return;
    memcpy(in, payload.data, payload.len), in[payload.len] = 0;
    const char* ids = strstr(in, "\"ids\"");
    if (ids && (ids = strchr(ids + 5, '"')) != nullptr) answer(ids + 1);
}
inline void start() {
    const vise_host_api_v1* a = host::api();
    if (a && a->subscribe_event && a->emit_event) a->subscribe_event(a->ctx, {kAsk, sizeof(kAsk) - 1}, heard, nullptr, &g_sub);
}
inline void stop() {  // the pictures go: none are left to draw
    const vise_host_api_v1* a = host::api();
    if (!a || !a->unsubscribe_event || !(g_sub.id || g_sub.generation)) return;
    a->unsubscribe_event(a->ctx, g_sub), g_sub = {};
    answer("");
}
}  // namespace share
