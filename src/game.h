// What every part of ViceGaragePics needs: the game's memory, read safely, and one frame of waiting that also keeps the time.
#pragma once
#include <windows.h>
#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>
#include "entry.h"
#include "host.h"
#include "natives_used.h"

constexpr uint32_t kBuild = 1794606036;
constexpr float kPi = 3.14159265f;
constexpr uint32_t kTextureClass = 0x61ECDB0;
constexpr int kWidth = 352, kHeight = 208;  // a picture, in pixels and in the app's own units

inline uint8_t* g_base = nullptr;

template <class... A> void logf(const char* f, A... a) {
    char b[500];
    snprintf(b, sizeof(b), f, a...);
    host::log((std::string("ViceGaragePics: ") + b).c_str());
}
// The call goes by way of a pointer that is read every time: Clang turns a plain memcpy of a few bytes into a bare read, which its __try does not cover.
inline void* (*volatile g_memcpy)(void*, const void*, size_t) = memcpy;
__declspec(noinline) inline bool copy(void* d, const void* s, size_t n) {
    __try {
        g_memcpy(d, s, n);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}
// Asked of Windows, without trying: for a number that may not be an address at all (a failed read is caught, but some runners log each one).
inline bool readable(uint64_t at, size_t n) {
    MEMORY_BASIC_INFORMATION m{};
    if (at < 0x10000 || !VirtualQuery(reinterpret_cast<void*>(at), &m, sizeof(m))) return false;
    return m.State == MEM_COMMIT && !(m.Protect & (PAGE_NOACCESS | PAGE_GUARD)) && at + n <= reinterpret_cast<uint64_t>(m.BaseAddress) + m.RegionSize;
}
template <class T> T get(uint64_t at) { T v{}; copy(&v, reinterpret_cast<const void*>(at), sizeof(v)); return v; }
// That the game's code at a place is the one this plugin was made for (build 1.0.2.1): a checksum (FNV-1a) of its first bytes, so that none of the
// game's code is kept in this plugin.
struct CodeSum { uint32_t at; uint8_t len; uint64_t sum; };
inline bool codeIs(const CodeSum& c) {
    uint8_t b[32];
    if (c.len > sizeof(b) || !copy(b, g_base + c.at, c.len)) return false;
    uint64_t h = 0xCBF29CE484222325ull;
    for (int i = 0; i < c.len; i++) h = (h ^ b[i]) * 0x100000001B3ull;
    return h == c.sum;
}
template <class R, class... A> R game(uint32_t rva, A... a) { return reinterpret_cast<R (*)(A...)>(g_base + rva)(a...); }
inline bool yes(BOOL b) { return (b & 0xFF) != 0; }
inline bool isTexture(uint64_t t) { return t && get<uint64_t>(t) == reinterpret_cast<uint64_t>(g_base) + kTextureClass; }

// How long frames take, milliseconds.
struct Times {
    double sum = 0, worst = 0;
    int n = 0, slow = 0;  // slow: over 50 ms
    void add(double ms) { sum += ms, n++, worst = (std::max)(worst, ms), slow += ms > 50; }
    std::string text() const { char b[90]; snprintf(b, sizeof(b), "%.1f ms a frame, worst %.0f, %d of %d over 50", n ? sum / n : 0, worst, slow, n); return b; }
};
inline Times g_times;
inline bool g_skipTime = false;  // other waiting lies between this frame and the last one
inline void frame() {
    static LARGE_INTEGER rate = [] { LARGE_INTEGER r; QueryPerformanceFrequency(&r); return r; }();
    static LARGE_INTEGER last = {};
    LARGE_INTEGER now;
    host::wait(0);
    QueryPerformanceCounter(&now);
    if (last.QuadPart && !g_skipTime) g_times.add((now.QuadPart - last.QuadPart) * 1000.0 / rate.QuadPart);
    last = now, g_skipTime = false;
}
