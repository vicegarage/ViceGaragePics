// The second camera: the game's mirror camera, pointed where we want, its picture copied off the card and pictures of ours made into textures.
// A mirror is made up for the frames in which we need one; the game's real mirrors stay as they are.
#pragma once
#include "game.h"
#include "still.h"

namespace camera {

constexpr uint32_t kSetCamera = 0x24931B0;    // (viewport, camera matrix, last frame's matrix)
constexpr uint32_t kMirrorCall = 0x1337413;    // the mirror's one call to it: E8 and a distance, the distance 4-byte aligned
constexpr CodeSum kSetCameraCode{kSetCamera, 16, 0x372A0D7C036F8CB0ull}, kMirrorCode{kMirrorCall, 9, 0xA0671AD8639F3BEEull};  // the call and what follows
constexpr uint32_t kFindMirror = 0xE43A60, kFindCall = 0x1337B79;  // the search, and its only call: at the start of the mirror's update
constexpr CodeSum kFindCode{kFindCall, 5, 0xC9A6B1C93DD03A62ull};
// Before the mirror's world is drawn, the screen's mirror pixels are marked (two calls, one after the other) and only those get drawn.
// With a made-up mirror nothing is marked, so the picture stays black: these can be left out or done another way.
constexpr uint32_t kMarkA = 0x25E83D0, kMarkB = 0x25EB040, kMarkCallA = 0x15B5532, kMarkCallB = 0x15B5537, kPipelineA = 0x7658A10, kPipelineB = 0x7658A20;
// The cause of the black picture (recorded frame, 2026-12-17): the mirror's depth starts at 1 = blocked, and the real mirror's surface then opens a hole in it.
// When 0x25E6AF0 says no, the game starts it at 0 = empty instead, without a hole. This is its call inside the mirror's clearing.
constexpr uint32_t kHole = 0x25E6AF0, kHoleCall = 0x25E6CB6;
constexpr CodeSum kHoleCode{kHoleCall, 5, 0x9B3C9D16CE8EDC9Eull};
// The last step of the mirror's drawing: its layers are handed over to be read. Its call in the drawing itself.
constexpr uint32_t kDone = 0x25E7060, kDoneCall = 0x329C0D1;
constexpr CodeSum kDoneCode{kDoneCall, 5, 0xBD3CFA16AED365A1ull};
// "May this mirror see outside?" (bit 6 of the switches): only then does its camera get the outdoor world and outdoor kinds of things. Its three calls, all in the mirror's own code.
constexpr uint32_t kOutside = 0xCDFF20, kOutsideCalls[3] = {0x1337066, 0x329B6B1, 0xCDFEA5};
constexpr CodeSum kOutsideCode[3] = {{kOutsideCalls[0], 5, 0x7C14B144AF77227Bull}, {kOutsideCalls[1], 5, 0x69C8F5E402D72012ull}, {kOutsideCalls[2], 5, 0x78A119F931F3F3B1ull}};
// The distance a call at `call` (E8 and 4 bytes) has to `target`: what the game's own calls hold, and what putBack writes back.
constexpr int32_t distance(uint32_t call, uint32_t target) { return static_cast<int32_t>(static_cast<int64_t>(target) - static_cast<int64_t>(call) - 5); }
// What the mirror's drawing gets for this frame, written just before its camera is set: one of three blocks of 0x180 bytes. +0x00 the mirror's camera seen from the
// player's, +0x80 its matrix, +0x150 / +0x160 / +0x170 the mirror's surface (what lies behind it is cut off) in world space, from the player's and from the mirror's camera.
constexpr uint32_t kFrameBlocks = 0x7658660, kFrameBlock = 0xA210D10, kPlayerCamera = 0x4F2B0E0;
constexpr float kAhead = 1.8f;  // how far the made-up mirror is from the player's camera, metres
constexpr float kCut = 0.15f;  // the surface goes this far in front of our camera, facing away from it
constexpr uint32_t kState = 0x68B91B0, kFade = 0x68BEC80, kRecord = 0x76584A0;


using SetCamera = void (*)(void*, const float*, const float*);
inline SetCamera g_real = nullptr;
inline uint8_t* g_relay = nullptr;  // never freed: a call may still be in it
inline bool g_hooked = false;
inline std::atomic<uint32_t> g_frames{0};  // frames drawn through our camera
inline std::atomic<float> g_angle{36};  // degrees from top to bottom
inline std::atomic<uint32_t> g_aimed{0};
inline float g_matrix[2][16] = {};

inline void look(float* m, const float* eye, const float* target) {
    float b[3] = {eye[0] - target[0], eye[1] - target[1], eye[2] - target[2]};
    const float n = std::sqrt(b[0] * b[0] + b[1] * b[1] + b[2] * b[2]), h = std::hypot(b[0], b[1]) / n;
    for (float& v : b) v /= n;
    const float r[3] = {-b[1] / h, b[0] / h, 0};
    const float u[3] = {b[1] * r[2] - b[2] * r[1], b[2] * r[0] - b[0] * r[2], b[0] * r[1] - b[1] * r[0]};
    memcpy(m, r, 12), memcpy(m + 4, u, 12), memcpy(m + 8, b, 12), memcpy(m + 12, eye, 12);
}

// From the script: where the camera stands and what it looks at.
inline void aim(const Vector3& eye, const Vector3& at) {
    const uint32_t next = g_aimed + 1;
    const float e[3] = {eye.x, eye.y, eye.z}, t[3] = {at.x, at.y, at.z};
    look(g_matrix[next & 1], e, t);
    g_aimed = next;
}

// The record of a mirror, from its corners: 0 top right, 1 bottom right, 2 bottom left, 3 top left, as seen from in front.
#pragma pack(push, 1)
struct Record {
    uint64_t entity; uint32_t group, portal;
    float corner[4][4];
    float scale, unknown54; int64_t id;
    float right[4], down[4], normal[4];
    uint32_t flags, pad94[3];
    float corner2[4][4];
    float plane[4];
    uint8_t inView;
};
#pragma pack(pop)
static_assert(offsetof(Record, id) == 0x58 && offsetof(Record, flags) == 0x90 && offsetof(Record, corner2) == 0xA0 && offsetof(Record, plane) == 0xE0 && offsetof(Record, inView) == 0xF0);
inline void fill(Record& m, const float (&c)[4][3], uint32_t flags) {
    float r[3], u[3], n[3], rl = 0, ul = 0;
    for (int k = 0; k < 3; k++) r[k] = c[1][k] - c[2][k], u[k] = c[0][k] - c[1][k], rl += r[k] * r[k], ul += u[k] * u[k];
    rl = std::sqrt(rl), ul = std::sqrt(ul);
    for (int k = 0; k < 3; k++) r[k] /= rl, u[k] /= ul;
    n[0] = r[1] * u[2] - r[2] * u[1], n[1] = r[2] * u[0] - r[0] * u[2], n[2] = r[0] * u[1] - r[1] * u[0];
    m.entity = 0, m.scale = 1;
    for (int i = 0; i < 4; i++)
        for (int k = 0; k < 4; k++) m.corner[i][k] = m.corner2[i][k] = k < 3 ? c[i][k] : 0;
    float d = 0;
    for (int k = 0; k < 3; k++) m.right[k] = r[k], m.down[k] = -u[k], m.normal[k] = m.plane[k] = n[k], d += n[k] * c[0][k];
    m.right[3] = m.down[3] = m.normal[3] = 0, m.plane[3] = -d;
    m.flags = flags, m.id = 1, m.inView = 1;
}

inline std::atomic<bool> g_on{false}, g_drawing{false};  // a made-up mirror is wanted; this frame has one (read by the drawing thread)
using FindMirror = void (*)();
inline FindMirror g_find = nullptr;
inline std::atomic<uint32_t> g_cornersTurn{0};
inline float g_corners[2][4][3] = {};
constexpr float kOpen = 50;
inline std::atomic<float> g_half{4};  // half the made-up mirror: as wide as the player's view, so that nothing is left out; the opening before our camera

inline void hkFindMirror() {
    g_find();
    auto& m = *reinterpret_cast<Record*>(g_base + kRecord);
    if (!g_on || m.id != -1 || *reinterpret_cast<uint32_t*>(g_base + kState) != 3) { g_drawing = false; return; }  // a real mirror goes first
    fill(m, g_corners[g_cornersTurn & 1], 0x585);
    *reinterpret_cast<float*>(g_base + kFade) = 1;
    g_drawing = true;
}

using Hole = bool (*)();
inline Hole g_hole = nullptr, g_outside = nullptr;
void onDrawingThread();
inline bool hkHole() {
    onDrawingThread();
    return g_drawing ? false : g_hole();
}
void onDrawn();
using Done = void (*)();
inline Done g_done = nullptr;
inline void hkDone() { g_done(), onDrawn(); }
inline bool hkOutside() { return g_drawing || g_outside(); }
// Is our mirror being drawn? Not while the game shows a mirror of its own, and not while it draws no mirrors at all. id and state for the log.
inline bool drawing(int* id = nullptr, uint32_t* state = nullptr) {
    if (id) *id = static_cast<int>(reinterpret_cast<Record*>(g_base + kRecord)->id);
    if (state) *state = *reinterpret_cast<uint32_t*>(g_base + kState);
    return g_drawing;
}

using PlayerCamera = void (*)(float*);
inline PlayerCamera g_playerCamera = nullptr;

inline void moveSurface(const float* m) {
    const uint32_t which = *reinterpret_cast<uint32_t*>(g_base + kFrameBlock);
    if (which > 2) return;
    auto* b = reinterpret_cast<float*>(g_base + kFrameBlocks + which * 0x180);
    alignas(16) float player[4] = {};
    g_playerCamera(player);
    const float n[3] = {-m[8], -m[9], -m[10]};
    float world = 0, fromPlayer = 0;
    for (int k = 0; k < 3; k++) {
        const float at = m[12 + k] + n[k] * kCut;
        world -= n[k] * at, fromPlayer -= n[k] * (at - player[k]);
        b[k] = m[12 + k] - player[k];
        for (int row = 0; row < 4; row++) b[0x20 + row * 4 + k] = m[row * 4 + k];
    }
    const float d[3] = {world, fromPlayer, -kCut};
    for (int i = 0; i < 3; i++) memcpy(b + 0x54 + i * 4, n, 12), b[0x57 + i * 4] = d[i];
    auto& record = *reinterpret_cast<Record*>(g_base + kRecord);  // for what is sorted out before drawing; filled in again next frame
    // The frame too: only what can be seen through it from the mirror's camera is drawn at all. Same opening as the made-up mirror has for the player, right before our camera.
    float c[4][3];
    const int rs[4] = {-1, -1, 1, 1}, us[4] = {1, -1, -1, 1};  // from the front: top right, bottom right, bottom left, top left
    for (int i = 0; i < 4; i++)
        for (int k = 0; k < 3; k++) c[i][k] = m[12 + k] + n[k] * kCut + (m[k] * rs[i] + m[4 + k] * us[i]) * kOpen;
    fill(record, c, record.flags);
}

inline void hkSetCamera(void* viewport, const float* camera, const float* last) {
    if (!g_drawing) return g_real(viewport, camera, last);
    // Only what the viewport gets is changed: the game's own matrix stays as it was, so nothing needs undoing.
    alignas(32) float now[16], before[16];
    memcpy(now, camera, sizeof(now));
    memcpy(before, last, sizeof(before));
    const float* want = g_matrix[g_aimed & 1];
    for (int row = 0; row < 4; row++) memcpy(now + row * 4, want + row * 4, 12), memcpy(before + row * 4, want + row * 4, 12);
    moveSurface(now);
    // The camera's own angle instead of the player's, which changes with every zoom: the viewport is the mirror's own copy, filled in again each frame, and the game
    // works out the rest from these right after this call.
    if (const float angle = g_angle; angle > 0) {
        auto* v = static_cast<uint8_t*>(viewport);
        float shape;
        memcpy(&shape, v + 0x6DC, 4);
        if (shape > 1 && shape < 4) {
            const float up = std::tan(angle * kPi / 360), side = up * shape;
            float was, edges[4];  // the four edges of the view at one metre: what the projection is made from
            memcpy(&was, v + 0x6F4, 4), memcpy(edges, v + 0x550, 16);
            if (was > .01f && was < 10)
                for (float& e : edges) e *= up / was;
            memcpy(v + 0x550, edges, 16);
            memcpy(v + 0x6D8, &angle, 4), memcpy(v + 0x6E8, &angle, 4), memcpy(v + 0x6F0, &side, 4), memcpy(v + 0x6F4, &up, 4);
        }
    }
    g_frames++;
    g_real(viewport, now, before);
}

// Points a call somewhere else, in one write (its distance lies within one aligned 16 bytes).
inline bool callTo(uint32_t call, int32_t distance) {
    uint8_t* at = g_base + call + 1;
    uint8_t* cell = reinterpret_cast<uint8_t*>(reinterpret_cast<uintptr_t>(at) & ~uintptr_t(15));
    const size_t in = at - cell;
    DWORD was;
    if (in > 12 || !VirtualProtect(cell, 16, PAGE_EXECUTE_READWRITE, &was)) return false;
    alignas(16) LONG64 now[2], next[2];
    memcpy(now, cell, 16);
    do {
        memcpy(next, now, 16);
        memcpy(reinterpret_cast<uint8_t*>(next) + in, &distance, 4);
    } while (!InterlockedCompareExchange128(reinterpret_cast<volatile LONG64*>(cell), next[1], next[0], now));
    VirtualProtect(cell, 16, was, &was);
    FlushInstructionCache(GetCurrentProcess(), at, 4);
    return true;
}

inline void putBack() {
    callTo(kMirrorCall, distance(kMirrorCall, kSetCamera)), callTo(kFindCall, distance(kFindCall, kFindMirror)), callTo(kHoleCall, distance(kHoleCall, kHole)), callTo(kDoneCall, distance(kDoneCall, kDone));
    for (int i = 0; i < 3; i++) callTo(kOutsideCalls[i], distance(kOutsideCalls[i], kOutside));
}

inline bool install() {
    if (!codeIs(kSetCameraCode) || !codeIs(kMirrorCode) || !codeIs(kFindCode) || !codeIs(kHoleCode) || !codeIs(kDoneCode) || !codeIs(kOutsideCode[0]) || !codeIs(kOutsideCode[1]) ||
        !codeIs(kOutsideCode[2]))
        return logf("the game's code is not what was expected: nothing hooked"), false;
    g_real = reinterpret_cast<SetCamera>(g_base + kSetCamera);
    g_playerCamera = reinterpret_cast<PlayerCamera>(g_base + kPlayerCamera);
    g_find = reinterpret_cast<FindMirror>(g_base + kFindMirror);
    g_done = reinterpret_cast<Done>(g_base + kDone), g_hole = reinterpret_cast<Hole>(g_base + kHole), g_outside = reinterpret_cast<Hole>(g_base + kOutside);
    // A jump to our function, close enough to the game's code for a call to reach.
    for (uintptr_t at = (reinterpret_cast<uintptr_t>(g_base) & ~uintptr_t(0xFFFF)) - 0x10000, i = 0; !g_relay && i < 0x4000; i++, at -= 0x10000)
        g_relay = static_cast<uint8_t*>(VirtualAlloc(reinterpret_cast<void*>(at), 0x1000, MEM_RESERVE | MEM_COMMIT, PAGE_EXECUTE_READWRITE));
    if (!g_relay) return logf("no memory near the game's code: nothing hooked"), false;
    const uint8_t jump[6] = {0xFF, 0x25, 0, 0, 0, 0};
    void* to[7] = {reinterpret_cast<void*>(hkDone), reinterpret_cast<void*>(hkSetCamera), reinterpret_cast<void*>(hkFindMirror), reinterpret_cast<void*>(hkHole), reinterpret_cast<void*>(hkOutside), reinterpret_cast<void*>(hkOutside), reinterpret_cast<void*>(hkOutside)};
    const uint32_t call[7] = {kDoneCall, kMirrorCall, kFindCall, kHoleCall, kOutsideCalls[0], kOutsideCalls[1], kOutsideCalls[2]};
    for (int i = 0; i < 7; i++) {
        uint8_t* page = g_relay + i * 16;
        memcpy(page, jump, 6);
        memcpy(page + 6, &to[i], 8);
        const int64_t d = page - (g_base + call[i] + 5);
        if (d != static_cast<int32_t>(d) || !callTo(call[i], static_cast<int32_t>(d))) return logf("a call could not be changed"), putBack(), false;
    }
    return g_hooked = true;
}

// The made-up mirror: 8 by 8 m, 1.8 m before the player's own camera and facing it, so that it covers their whole view.
// It only has to cover the player's screen: of the mirror's picture the game draws the part the mirror covers there (a mirror of 1 m left most of it old).
// Where the studio may stand is decided elsewhere: by the surface in front of OUR camera (moveSurface) and the player's camera's place (main.cpp, under).
inline void hold() {
    const Vector3 e = CAM::GET_FINAL_RENDERED_CAM_COORD(), a = CAM::GET_FINAL_RENDERED_CAM_ROT(2);
    const float f[3] = {-std::sin(a.z) * std::cos(a.x), std::cos(a.z) * std::cos(a.x), std::sin(a.x)}, r[3] = {std::cos(a.z), std::sin(a.z), 0};
    const float u[3] = {r[1] * f[2] - r[2] * f[1], r[2] * f[0] - r[0] * f[2], r[0] * f[1] - r[1] * f[0]}, at[3] = {e.x, e.y, e.z};
    const uint32_t next = g_cornersTurn + 1;
    const float half = g_half;
    const int rs[4] = {1, 1, -1, -1}, us[4] = {1, -1, -1, 1};
    for (int i = 0; i < 4; i++)
        for (int k = 0; k < 3; k++) g_corners[next & 1][i][k] = at[k] + f[k] * kAhead + (r[k] * rs[i] + u[k] * us[i]) * half;
    g_cornersTurn = next;
}

// ---- Copies and textures ----
// All of it happens on the drawing thread while the mirror is drawn (its context then has a list open). The copy is taken right behind the mirror's drawing: later the layers' memory
// may be given to something else drawn in the same frame (on cards with little memory it is).
// The game's own functions, as its photo code and its video player use them: an item that copies a texture's first level, the copy into it (recorded, not waited for),
// its release; a texture's description (14 bytes), a texture made from pixels, its release.
constexpr uint32_t kItemNew = 0x5CAC460, kItemCopy = 0x979650, kItemFreeCopy = 0x1F79130, kItemFree = 0x18EF680, kTexDesc = 0x501F4A0, kTexNew = 0x5204E60, kTexLock = 0x5121690, kTexUnlock = 0x4E8ABE0;
constexpr uint32_t kFinished = 0x7658968, kLayers = 0x76585A0;  // the mirror's colour layers: paint colour, surface direction, ...
// What a texture is used for next, told the way the game tells it before its own copies. The card may keep a layer that was drawn into packed, and unpacks it only when told
// that something else comes next. Said of a texture for the first time in a list, the game sends it ahead of the whole list; from the second time on it stands where it was said.
constexpr uint32_t kStateAsk = 0x4DBCE00, kStateSend = 0x4E34020, kTextureCount = 0xA943AB8;
constexpr uint16_t kRead = 0x103, kCopyFrom = 0x118;
constexpr CodeSum kStillCode[] = {{kItemNew, 8, 0x630C1CBC810CD398ull}, {kItemCopy, 8, 0x8D2A78D8959EC45Eull}, {kItemFreeCopy, 8, 0x08AE6B056265385Cull},
    {kItemFree, 8, 0x9D526B698567FC3Cull}, {kTexDesc, 8, 0xC20A471A2AEFF874ull}, {kTexNew, 8, 0xE2EAC57E42B80A6Eull}, {kTexLock, 8, 0x1D8C6E68BC5519D1ull},
    {kTexUnlock, 8, 0x56CF3D0F4BF2505Full}, {kStateAsk, 24, 0x2230E5ED0D3AECDBull}, {kStateSend, 16, 0x44659014E96B6F0Dull}};

// Every copy is kept in the game's own memory, over 30 MB a layer on a 4K screen. When that is full, the game's own way in stops the game: it takes a lock and raises a breakpoint. So the
// allocator itself is asked first: it answers null. (vtable: the first is allocate(this, bytes, alignment).) The one of a thread goes before the one of all.
constexpr uint32_t kAllocator = 0xAAD45B0, kThreadAllocator = 0x13A8, kFreeMemory = 0x3AB0, kBitsOf = 0x4D9F3C0;
constexpr CodeSum kRoomCode[] = {{kFreeMemory, 16, 0xE9C4A859169EE7C1ull}, {kBitsOf, 16, 0x2390E98C5B032226ull}};
constexpr size_t kLeave = 8 << 20;  // four of these stay for the game itself

struct Grab { uint64_t texture = 0, item = 0; };
inline Grab g_grabs[7];  // 0 the finished picture, then the layers drawn before any light: 1 paint colour, 2 surface, 3 how much it mirrors, 4 kind, 6 the car's clear coat
inline std::atomic<bool> g_more{false};  // the finished picture and layer 5 too, which nothing needs
inline std::atomic<int> g_step{0};  // 0 nothing, 1 copy wanted, 2 copy recorded, 3 release wanted, 4 texture wanted, 5 its pixels, -1 failed
inline std::atomic<uint32_t> g_drawn{0};
inline const void* g_pixels = nullptr;
inline std::atomic<bool> g_noRoom{false};   // the last copy was not made: the game's memory is too full
inline std::atomic<bool> g_stopped{false};  // the game stopped inside one of its functions: one of its locks may be held for good, so none of them is called again
inline uint64_t g_made = 0;

// How far into a thread's slots the game's own block is, bytes. 0 when the game is the program itself. When it runs inside another one, that one has changed every
// "mov r, gs:[58h]" of the game into a call of "mov r, gs:[58h] / lea r, [r + distance] / ret": the distance is read there. -1: neither.
inline int32_t threadSlot(const uint8_t* at) {
    if (at[0] == 0x65 && at[2] == 0x8B) return 0;
    if (at[0] != 0xE8) return -1;
    int32_t d;
    memcpy(&d, at + 1, 4);
    const uint8_t* t = at + 5 + d;
    if (t[0] != 0x65 || t[2] != 0x8B || t[10] != 0x8D || t[16] != 0xC3) return -1;
    memcpy(&d, t + 12, 4);
    return d;
}
constexpr uint32_t kThreadLoad = 0x25E6CE8;
// The game's own block of this thread.
inline uint64_t threadBlock() {
    const int32_t slot = threadSlot(g_base + kThreadLoad);
    return slot < 0 || slot > 0x2000 ? 0 : *reinterpret_cast<uint64_t*>(__readgsqword(0x58) + slot);
}
inline uint64_t drawingContext() {
    const uint64_t block = threadBlock();
    return block ? *reinterpret_cast<uint64_t*>(block + 0x12A8) : 0;
}

inline bool layersAre(uint64_t context, uint16_t state) {
    for (const Grab& g : g_grabs) {
        if (!g.item) continue;
        if (static_cast<uint16_t>(get<uint16_t>(g.texture + 0x12) - 1) >= *reinterpret_cast<uint16_t*>(g_base + kTextureCount)) return false;
        alignas(8) uint8_t all[8];  // every part of it
        memset(all, 0xFF, sizeof(all));
        *reinterpret_cast<uint8_t*>(context + 0x121A4) = 1;
        game<void>(kStateAsk, context, uint64_t{0}, g.texture, static_cast<void*>(all), static_cast<uint32_t>(state));
    }
    game<void>(kStateSend, context + 0x12780);
    return true;
}

// Whether the game's memory has room for copies of these textures, with some left for the game. On the drawing thread.
inline bool roomFor(const uint64_t* textures, int n) {
    const uint64_t block = threadBlock();
    void* a = block ? *reinterpret_cast<void**>(block + kThreadAllocator) : nullptr;
    if (!a) a = *reinterpret_cast<void**>(g_base + kAllocator);
    if (!a) return false;
    const auto ask = **reinterpret_cast<void* (***)(void*, size_t, size_t)>(a);
    void* got[16] = {};
    int all = 0;
    bool room = true;
    for (int i = 0; room && i < n + 4 && all < 16; i++) {
        size_t bytes = kLeave;
        if (i < n) {
            if (!textures[i]) continue;
            const size_t row = (get<uint16_t>(textures[i] + 0x38) * size_t{game<uint32_t>(kBitsOf, get<uint8_t>(textures[i] + 0x3F))} / 8 + 255) & ~size_t{255};
            bytes = row * get<uint16_t>(textures[i] + 0x3A) + 0x20000;  // more than what is asked for
        }
        room = (got[all] = ask(a, bytes, 16)) != nullptr;
        all += room;
    }
    while (all) game<void>(kFreeMemory, got[--all]);
    return room;
}
inline void freeItems() {
    for (Grab& g : g_grabs)
        if (g.item) game<void>(kItemFreeCopy, g.item), game<void>(kItemFree, g.item), g = {};
}
inline int onFault(uint32_t code) {
    if (code == EXCEPTION_BREAKPOINT) g_stopped = true;
    return EXCEPTION_EXECUTE_HANDLER;
}
inline int stillStep(int what) {
    __try {
        const uint64_t context = drawingContext();
        if (!context) return -1;
        if (what == 1) {
            const uint64_t layers = *reinterpret_cast<uint64_t*>(g_base + kLayers) ? reinterpret_cast<uint64_t>(g_base) + kLayers : 0;
            uint64_t from[7] = {*reinterpret_cast<uint64_t*>(g_base + kFinished)};
            for (int i = 1; i < 7; i++) {  // a layer is a target, its texture at +8
                const uint64_t target = layers ? get<uint64_t>(layers + 8ull * (i - 1)) : 0;
                from[i] = target ? get<uint64_t>(target + 8) : 0;
            }
            uint64_t want[7] = {};
            for (int i = 0; i < 7; i++) {
                const bool ours = from[i] && get<uint64_t>(from[i]) == reinterpret_cast<uint64_t>(g_base) + 0x61ECDB0;
                const bool wanted = i == 1 || i == 2 || i == 3 || i == 4 || i == 6;  // what our own light is worked out from
                if (!ours && wanted) return -1;
                if (ours && (wanted || g_more)) want[i] = from[i];
            }
            freeItems();  // of a try that came to nothing
            g_noRoom = !roomFor(want, 7);
            if (g_noRoom) return -1;
            for (int i = 0; i < 7; i++)
                if (want[i]) g_grabs[i] = {want[i], game<uint64_t>(kItemNew, want[i])};
            if (!layersAre(context, kRead) || !layersAre(context, kCopyFrom)) return freeItems(), -1;
            for (const Grab& g : g_grabs) {
                if (!g.item) continue;
                *reinterpret_cast<uint8_t*>(context + 0x121A4) = 1;
                game<void>(kItemCopy, context, g.item);
            }
            layersAre(context, kRead);  // as the game left them
            return 2;
        }
        if (what == 3) {
            freeItems();
            return 0;
        }
        if (what == 4) {
            alignas(16) uint8_t desc[32] = {}, none[16] = {};
            struct { const void* from; uint64_t size, rest[4]; } data = {g_pixels, uint64_t{kWidth} * kHeight * 4, {}};
            game<void>(kTexDesc, static_cast<void*>(desc), static_cast<uint8_t>(0x1C), static_cast<uint32_t>(kWidth), static_cast<uint32_t>(kHeight), 1u, 0u, 0u, 1u, 1u);
            g_made = game<uint64_t>(kTexNew, uint64_t{0}, static_cast<void*>(desc), 3u, 2u, static_cast<void*>(&data), 8u, 1u, static_cast<void*>(none), uint64_t{0}, uint64_t{0});
            return g_made ? 5 : -1;
        }
        if (what == 5) {  // written once more through a lock, a frame later: its end is what sends the pixels to the card
            alignas(16) struct { uint8_t* to; uint32_t pitch, slice; uint64_t rest[4]; uint64_t texture; uint32_t part; uint8_t mode, pad[3]; } lock = {};
            static_assert(offsetof(decltype(lock), texture) == 0x30 && offsetof(decltype(lock), mode) == 0x3C);
            lock.texture = g_made, lock.mode = 2;
            if (!(game<uint32_t>(kTexLock, static_cast<void*>(&lock)) & 0xFF)) return -1;
            const uint32_t row = kWidth * 4u;
            if (lock.to && lock.pitch >= row)
                for (int y = 0; y < kHeight; y++) memcpy(lock.to + static_cast<size_t>(y) * lock.pitch, static_cast<const uint8_t*>(g_pixels) + static_cast<size_t>(y) * row, row);
            game<void>(kTexUnlock, static_cast<void*>(&lock));
            return lock.to && lock.pitch >= row ? 0 : -1;
        }
    } __except (onFault(GetExceptionCode())) {
        return -1;
    }
    return what;
}

inline void onDrawingThread() {
    g_drawn++;
    const int what = g_step;
    if (what == 3 || what == 4 || what == 5) g_step = stillStep(what);
}
inline void onDrawn() {
    if (g_step == 1) g_step = stillStep(1);
}

inline void frame() { hold(), ::frame(); }
inline bool waitStep(int until) {
    for (int i = 0; i < 150; i++) {
        if (g_step == until) return true;
        if (g_step < 0) break;
        frame();
    }
    return false;
}

inline bool codeAsExpected() {
    for (const CodeSum& c : kStillCode)
        // The program that runs the game may replace the functions that copy, and those that say what a texture is used for next (Tequila's native renderer
        // does): they then start with a jump, and do the same work when called.
        if (!codeIs(c) && !((c.at == kItemCopy || c.at == kItemFreeCopy || c.at == kTexLock || c.at == kTexUnlock || c.at == kStateAsk || c.at == kStateSend) && (g_base[c.at] == 0xE9 || g_base[c.at] == 0xFF))) {
            logf("the game's code at %X is not what was expected", c.at);
            return false;
        }
    for (const CodeSum& c : kRoomCode)
        if (!codeIs(c)) return logf("the game's code at %X is not what was expected", c.at), false;
    return true;
}

// The mirror's layers as they are now; nothing waits for the card.
inline bool copyLayers() {
    if (g_stopped) return false;
    g_noRoom = false, g_step = 1;
    if (!waitStep(2)) return g_step = 0, false;
    for (const uint32_t then = g_drawn; g_drawn - then < 6;) frame();
    return true;
}
inline still::Layer layerOf(int i) {
    const uint64_t t = g_grabs[i].item;
    if (!t || !*reinterpret_cast<uint64_t*>(t + 0x50)) return {};  // read in place: not the copy we asked for
    return {*reinterpret_cast<const uint8_t**>(t + 0x18), *reinterpret_cast<uint16_t*>(t + 8), *reinterpret_cast<uint16_t*>(t + 0xA), static_cast<int>(*reinterpret_cast<uint32_t*>(t + 0x58))};
}
inline void releaseLayers() { if (!g_stopped) g_step = 3, waitStep(0); }

// A texture out of kWidth x kHeight pixels, which must stay until this returns. 0 when the game made none.
inline uint64_t textureOf(const std::vector<uint32_t>& pixels) {
    if (g_stopped || pixels.size() != static_cast<size_t>(kWidth) * kHeight) return 0;
    g_pixels = pixels.data(), g_made = 0, g_step = 4;
    if (!waitStep(0)) return g_step = 0, 0;
    return isTexture(g_made) ? g_made : 0;
}
}  // namespace camera
