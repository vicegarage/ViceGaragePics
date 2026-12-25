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
// What was bought for a boat at Rub 'n' Tug only ViceGarageBoats knows. It tells for each boat a number that changes with it (kMarks, "marks": key:number in hex, 0
// nothing; asked for with kAskMarks), and puts that work on the copy in the studio when asked (kDress, "boat": key and the copy's two numbers), then says so (kDressed).
constexpr char kAskMarks[] = "vicegarage.boats.marks.ask", kMarks[] = "vicegarage.boats.marks", kDress[] = "vicegarage.boats.dress", kDressed[] = "vicegarage.boats.dressed";
inline vise_handle_t g_marksSub{}, g_dressedSub{};
inline std::atomic<bool> g_changed{false};      // a boat's work: look whose picture is right
inline std::atomic<uint64_t> g_dressedNow{0};  // key and number of the copy that has it on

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
inline void send(const char* name, const char* json) {
    const vise_host_api_v1* a = host::api();
    if (a && a->emit_event) a->emit_event(a->ctx, {name, strlen(name)}, {json, strlen(json)}, 0);
}
inline const char* text(vise_str_view_t payload, const char* field, char* in, size_t room) {
    if (payload.len >= room) return nullptr;
    memcpy(in, payload.data, payload.len), in[payload.len] = 0;
    const char* p = strstr(in, field);
    return p ? p + strlen(field) : nullptr;
}
inline void VISE_CALL marks(void*, vise_str_view_t, vise_str_view_t payload) {
    static thread_local char in[1200];
    const char* p = text(payload, "\"marks\":\"", in, sizeof(in));
    AcquireSRWLockExclusive(&cars::g_shopLock);
    for (unsigned key = 0, mark = 0; p && sscanf_s(p, "%X:%X", &key, &mark) == 2; p = strchr(p, ' '), p = p ? p + 1 : p)
        if (const auto at = cars::g_shop.find(key); (at == cars::g_shop.end() ? 0 : at->second) != mark) cars::g_shop[key] = mark, g_changed = true;
    ReleaseSRWLockExclusive(&cars::g_shopLock);
}
inline void VISE_CALL dressed(void*, vise_str_view_t, vise_str_view_t payload) {
    char in[128];
    unsigned key = 0, mark = 0;
    if (const char* p = text(payload, "\"boat\":\"", in, sizeof(in)); p && sscanf_s(p, "%X %X", &key, &mark) == 2) g_dressedNow = static_cast<uint64_t>(key) << 32 | mark;
}
inline void askMarks() { send(kAskMarks, "{\"v\":1}"); }  // from the script, before the looks are compared: the answer has come when this returns
// From the script: the copy gets what was bought for its boat. false: it doesn't have it, so no picture now.
inline bool dress(const cars::Car& c, const Entity& copy) {
    if (!c.made.shop) return true;
    uint64_t v[2];
    memcpy(v, &copy, sizeof(v));
    char json[96];
    snprintf(json, sizeof(json), "{\"v\":1,\"boat\":\"%08X %llX %llX\"}", c.key, static_cast<unsigned long long>(v[0]), static_cast<unsigned long long>(v[1]));
    g_dressedNow = 0, send(kDress, json);
    const uint64_t want = static_cast<uint64_t>(c.key) << 32 | c.made.shop;
    for (const uint64_t until = GetTickCount64() + 4000; !g_dressedNow && GetTickCount64() < until;) camera::frame();
    return g_dressedNow == want || (logf("car %08X: %s", c.key, g_dressedNow ? "its work from Rub 'n' Tug has changed meanwhile" : "ViceGarageBoats didn't put its work on"), false);
}
inline void start() {
    const vise_host_api_v1* a = host::api();
    if (a && a->subscribe_event && a->emit_event) a->subscribe_event(a->ctx, {kAsk, sizeof(kAsk) - 1}, heard, nullptr, &g_sub);
    if (!a || !a->subscribe_event || !a->emit_event) return;
    a->subscribe_event(a->ctx, {kMarks, sizeof(kMarks) - 1}, marks, nullptr, &g_marksSub), a->subscribe_event(a->ctx, {kDressed, sizeof(kDressed) - 1}, dressed, nullptr, &g_dressedSub);
}
inline void stop() {  // the pictures go: none are left to draw
    const vise_host_api_v1* a = host::api();
    for (vise_handle_t* h : {&g_marksSub, &g_dressedSub})
        if (a && a->unsubscribe_event && (h->id || h->generation)) a->unsubscribe_event(a->ctx, *h), *h = {};
    if (!a || !a->unsubscribe_event || !(g_sub.id || g_sub.generation)) return;
    a->unsubscribe_event(a->ctx, g_sub), g_sub = {};
    answer("");
}
}  // namespace share
