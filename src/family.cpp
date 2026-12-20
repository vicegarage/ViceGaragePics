#include "family.h"

#include <windows.h>

#include <atomic>
#include <cstddef>
#include <cstdio>
#include <cstring>

#include "host.h"
#include "vise.h"

namespace family {
namespace {

// What the mods share: found through a name that is the same for all of them in this process, and never freed.
struct Shared {
    uint32_t size, version;
    SRWLOCK lock;
    Section* sections[8];
    const void* keeper;  // the mod that has the entry
};
constexpr int kSections = 8, kRows = 32;
Shared* g_shared;
HANDLE g_name;
Section* g_mine;

vise_handle_t g_entry{}, g_hud{};
bool g_has;
std::atomic<bool> g_open{false};
std::atomic<ULONGLONG> g_openedAt{0};
SRWLOCK g_pageLock = SRWLOCK_INIT;
Page g_page;

vise_str_view_t view(const char* s) { return {s, strlen(s)}; }
void say(const char* what, const char* more = "") {
    char b[200];
    snprintf(b, sizeof(b), "%s: the ViceGarage menu: %s%s", g_mine ? g_mine->name : "?", what, more);
    host::log(b);
}

Shared* shared() {
    if (g_shared) return g_shared;
    wchar_t name[64];
    swprintf_s(name, L"Local\\ViceGarageFamily1-%lu", GetCurrentProcessId());
    if (!g_name) g_name = CreateFileMappingW(INVALID_HANDLE_VALUE, nullptr, PAGE_READWRITE, 0, sizeof(void*), name);
    auto* at = g_name ? static_cast<void**>(MapViewOfFile(g_name, FILE_MAP_ALL_ACCESS, 0, 0, sizeof(void*))) : nullptr;
    if (!at) return nullptr;
    auto* fresh = static_cast<Shared*>(VirtualAlloc(nullptr, sizeof(Shared), MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE));
    if (fresh) {
        fresh->size = sizeof(Shared), fresh->version = 1;
        void* was = InterlockedCompareExchangePointer(at, fresh, nullptr);
        if (was) VirtualFree(fresh, 0, MEM_RELEASE);
        g_shared = was ? static_cast<Shared*>(was) : fresh;
    }
    UnmapViewOfFile(at);
    return g_shared;
}

// All rows, the sections in their order. The caller holds the lock: no mod leaves while its section is in use.
struct All {
    Row rows[kRows];
    const Section* of[kRows];
    int32_t number[kRows], count = 0;
};
void collect(All& a) {
    const Section* s[kSections];
    int n = 0;
    for (const Section* one : g_shared->sections) {
        if (!one) continue;
        int i = n++;
        for (; i > 0 && s[i - 1]->order > one->order; i--) s[i] = s[i - 1];
        s[i] = one;
    }
    for (int i = 0; i < n; i++) {
        const int32_t got = s[i]->rows(a.rows + a.count, kRows - a.count);
        for (int32_t k = 0; k < got && a.count < kRows; k++, a.count++) a.of[a.count] = s[i], a.number[a.count] = k;
    }
}

const vise_host_api_v1* api() { return host::api(); }

void shut() {
    g_open = false;
    if (const auto* a = api()) a->return_to_pause_entry(a->ctx, g_entry);
}

void take(Key k) {
    if (k == kNone || !g_open) return;
    static All a;  // under the page's lock
    AcquireSRWLockShared(&g_shared->lock);
    AcquireSRWLockExclusive(&g_pageLock);
    a.count = 0;
    collect(a);
    const Page::Does does = g_page.key(k, a.rows, a.count);
    if (does == Page::press) a.of[g_page.at]->press(a.number[g_page.at], k);
    ReleaseSRWLockExclusive(&g_pageLock);
    ReleaseSRWLockShared(&g_shared->lock);
    if (does == Page::close) shut();
}

int32_t VISE_CALL selected(void*, vise_handle_t entry) {
    const auto* a = api();
    if (!a || g_open) return 1;
    if (const vise_status_t s = a->set_pause_page_active(a->ctx, entry, 1); s != VISE_OK) return say("not opened: ", vise_status_name(s)), 1;
    AcquireSRWLockExclusive(&g_pageLock);
    g_page = Page{};
    ReleaseSRWLockExclusive(&g_pageLock);
    g_openedAt = GetTickCount64();
    g_open = true;
    return 1;
}

int32_t VISE_CALL commanded(void*, vise_handle_t, const vise_pause_command_v1* c) {
    if (!g_open) return 0;
    // The game's own commands, so keyboard and controller alike. One of them moves: across and down, -1 to 1, are in it.
    constexpr uint64_t kMove = 0x63179F0, kB = 0x6318200;
    int8_t by[2]{};
    SIZE_T got = 0;
    Key k = c->kind == VISE_PAUSE_CMD_ACCEPT ? kSelect : c->event_rva == kB ? kBack : kNone;
    if (c->event_rva == kMove && c->event && ReadProcessMemory(GetCurrentProcess(), static_cast<const uint8_t*>(c->event) + 0x10, by, sizeof(by), &got))
        k = by[1] < 0 ? kUp : by[1] > 0 ? kDown : by[0] < 0 ? kLeft : by[0] > 0 ? kRight : kNone;
    take(k);
    return 1;  // and nothing else reaches the pause menu behind the page
}

// ---- how it looks ----
struct Colour { float r, g, b; };
constexpr Colour kWhite{1, 1, 1}, kGrey{0.68f, 0.68f, 0.74f}, kPink{0.89f, 0.2f, 0.47f}, kTeal{0.36f, 0.85f, 0.72f}, kDark{0.07f, 0.06f, 0.11f};
struct Pen {
    const vise_draw_api_v1* d;
    float unit;  // a 1080th of the window's height
    float line;  // how high the typeface is at scale 1
    void box(float x, float y, float w, float h, Colour c, float a, float round = 0) const { d->draw_rect(d->ctx, x * unit, y * unit, w * unit, h * unit, c.r, c.g, c.b, a, round * unit); }
    void text(float x, float y, const char* t, float high, Colour c, int align = VISE_TEXT_ALIGN_LEFT) const {
        d->draw_text(d->ctx, x * unit, y * unit, view(t), high * unit / line, c.r, c.g, c.b, 1, align);
    }
    float wide(const char* t, float high) const {
        float w = 0, h = 0;
        d->measure_text(d->ctx, view(t), high * unit / line, &w, &h);
        return w / unit;
    }
    float wrapped(float x, float y, float w, const char* t, float high, Colour c) const {  // how far down it went
        char row[200] = "";
        for (const char* p = t; *p || row[0];) {
            const char* end = p;
            while (*end && *end != ' ') end++;
            char longer[200];
            snprintf(longer, sizeof(longer), "%s%s%.*s", row, row[0] ? " " : "", static_cast<int>(end - p), p);
            if (*p && (!row[0] || wide(longer, high) <= w)) {
                strcpy_s(row, longer);
                p = *end ? end + 1 : end;
                if (*p) continue;
            }
            text(x, y, row, high, c), y += high * 1.3f, row[0] = 0;
        }
        return y;
    }
};

void VISE_CALL draw(void*, const vise_draw_api_v1* d) {
    if (!g_open || !d || d->size < offsetof(vise_draw_api_v1, measure_text) + sizeof(d->measure_text)) return;
    static All a;  // one thread draws
    AcquireSRWLockShared(&g_shared->lock);
    a.count = 0;
    collect(a);
    ReleaseSRWLockShared(&g_shared->lock);
    AcquireSRWLockShared(&g_pageLock);
    const Page page = g_page;
    ReleaseSRWLockShared(&g_pageLock);
    float w = 0, h = 0;
    d->measure_text(d->ctx, view("Ag"), 1, &w, &h);
    const Pen p{d, d->viewport_height / 1080, h > 0 ? h : 16};
    const float across = d->viewport_width / p.unit, wide = 1080, left = (across - wide) / 2, right = left + wide;
    p.box(0, 0, across, 1080, kDark, 0.93f);
    p.box(left, 112, 8, 58, kPink, 1);
    p.text(left + 28, 110, "ViceGarage", 58, kWhite);
    constexpr float kTop = 200, kRoom = 650;  // below it: the note or the question, and the keys
    int32_t heads = 0, above = 0;
    for (int32_t i = 0; i < a.count; i++) {
        heads += !i || a.of[i] != a.of[i - 1];
        if (i == page.at) above = heads;
    }
    const Lay l = lay(a.count, heads, above, page.at, kRoom);
    const auto seen = [&](float at, float high) { return at >= kTop - 1 && at + high <= kTop + kRoom + 1; };
    const float high = l.pitch - 6, text = high < 44 ? high / 44 : 1;
    float y = kTop - l.up;
    for (int32_t i = 0; i < a.count; i++) {
        if (!i || a.of[i] != a.of[i - 1]) {
            y += i ? kGap : 0;
            char title[64];
            snprintf(title, sizeof(title), "%s  %s", a.of[i]->name, a.of[i]->version);
            if (seen(y, kTitle)) p.text(left, y, title, 24, kTeal);
            y += kTitle;
        }
        const Row& r = a.rows[i];
        const bool here = i == page.at, in = seen(y, high);
        if (in) {
            p.box(left, y, wide, high, here ? kPink : kWhite, here ? 1 : 0.07f, 4);
            p.text(left + 20, y + (high - 30 * text) / 2, r.label, 30 * text, kWhite);
            p.text(left + 560, y + (high - 26 * text) / 2, r.state, 26 * text, here ? kWhite : kGrey);
        }
        if (in && r.value[0]) {
            char v[48];
            snprintf(v, sizeof(v), here && r.does & kCanChange ? "<  %s  >" : "%s", r.value);
            p.text(right - 20, y + (high - 30 * text) / 2, v, 30 * text, kWhite, VISE_TEXT_ALIGN_RIGHT);
        }
        y += l.pitch;
    }
    if (page.at < a.count) {
        const Row& r = a.rows[page.at];
        y = kTop + (l.high < kRoom ? l.high : kRoom) + 20;
        if (page.asking) {
            y = p.wrapped(left, y, wide, r.ask, 28, kWhite) + 14;
            for (int i = 0; i < 2; i++) {
                p.box(left + i * 180, y, 160, 50, (i == 1) == page.yes ? kPink : kWhite, (i == 1) == page.yes ? 1 : 0.1f, 4);
                p.text(left + i * 180 + 80, y + 10, i ? "Yes" : "No", 28, kWhite, VISE_TEXT_ALIGN_CENTER);
            }
        } else {
            p.wrapped(left, y, wide, r.note, 25, kGrey);
        }
        char can[160] = "";
        if (!page.asking && r.does & kCanChange) strcat_s(can, "Left / Right: change      ");
        if (page.asking) strcat_s(can, "Left / Right: choose      Select: answer      ");
        else if (r.does & kCanSelect) strcat_s(can, "Select: "), strcat_s(can, r.select), strcat_s(can, "      ");
        strcat_s(can, "Back: close");
        p.text(right, 1000, can, 25, kGrey, VISE_TEXT_ALIGN_RIGHT);
    }
}

// Null when the entry is there.
const char* enter() {
    const auto* a = api();
    if (!a || !a->register_pause_entry || !a->set_pause_page_active || !a->return_to_pause_entry || !a->register_hud) return "this VISE has none";
    vise_status_t s;
    if (!g_hud.id && !g_hud.generation)
        if (s = a->register_hud(a->ctx, draw, nullptr, &g_hud); s != VISE_OK) return vise_status_name(s);
    vise_pause_entry_desc_v1 d{};
    d.size = sizeof(d), d.label = view("ViceGarage"), d.on_select = selected, d.on_command = commanded;
    s = a->register_pause_entry(a->ctx, &d, &g_entry);
    return s == VISE_OK ? nullptr : vise_status_name(s);
}

}  // namespace

void join(Section* mine) {
    g_mine = mine;
    if (!shared()) return say("off: no memory to share");
    AcquireSRWLockExclusive(&g_shared->lock);
    bool in = false;
    for (Section*& s : g_shared->sections)
        if (!in && !s) s = mine, in = true;
    ReleaseSRWLockExclusive(&g_shared->lock);
    if (!in) say("no room for one more section");
}

void keep() {
    static ULONGLONG next = 0;
    if (!g_shared) return;
    const ULONGLONG now = GetTickCount64();
    if (g_open && now - g_openedAt > 1000) g_open = false;  // scripts stand still in the pause menu: it is closed
    if (g_has || now < next) return;
    next = now + 1000;
    AcquireSRWLockExclusive(&g_shared->lock);
    const bool mine = !g_shared->keeper;
    if (mine) g_shared->keeper = g_mine;
    ReleaseSRWLockExclusive(&g_shared->lock);
    if (!mine) return;
    const char* why = enter();
    g_has = !why;
    static const char* told = nullptr;
    if (why != told) told = why, say(why ? "no entry: " : "the entry is this mod's", why ? why : "");
    if (g_has) return;
    AcquireSRWLockExclusive(&g_shared->lock);
    g_shared->keeper = nullptr;
    ReleaseSRWLockExclusive(&g_shared->lock);
    next = now + 10000;
}

// VISE takes the entry out itself when the mod stops. It waits for a key still being handled, so nothing is asked of it under our lock.
void leave() {
    g_open = false;
    if (!g_shared) return;
    AcquireSRWLockExclusive(&g_shared->lock);
    for (Section*& s : g_shared->sections)
        if (s == g_mine) s = nullptr;
    if (g_shared->keeper == g_mine) g_shared->keeper = nullptr;
    ReleaseSRWLockExclusive(&g_shared->lock);
    if (g_name) CloseHandle(g_name), g_name = nullptr;
}

}  // namespace family
