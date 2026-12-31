// The pictures in the app. Each car's picture joins the game's own icon set under a name of its own; when the app builds a row for a car, the row gets that name
// instead of the plain car icon, and the row grows to fit it. Nothing of the game's own icons changes.
#pragma once
#include <map>
#include "cars.h"

namespace app {
constexpr uint64_t kBlips = 0x6D1CC0F2D54799BBull;
constexpr uint32_t kWhite = 0x6B36372A, kRowAdded = 0x5915100, kImageChanged = 0x22CA4F0;
constexpr uint32_t kKinds[] = {0x682549AA, 0xAC87DCA2, 0xE3C9FC15, 0x64B67C65, 0x525CC367};  // BLIP_CAR, _MOTORCYCLE, _VAN, _BICYCLE, _BOAT
constexpr CodeSum kRowCode{kRowAdded, 9, 0x1C9725A5486C6443ull}, kImageCode{kImageChanged, 7, 0xC858BCE9EC36E5E5ull};

struct Picture { uint32_t name = 0; uint64_t look = 0, texture = 0; std::vector<uint32_t> pixels; };
inline std::map<uint32_t, Picture> g_pictures;  // by car key; written by the script with the lock held
inline SRWLOCK g_lock = SRWLOCK_INIT;

// The game's hash (joaat) of "vicegarage_" and the key in eight small hex digits: a script that knows the key can name the picture (share.h).
inline uint32_t nameOf(uint32_t key) {
    char name[24];
    snprintf(name, sizeof(name), "vicegarage_%08x", key);
    uint32_t h = 0;
    for (const char* p = name; *p; p++) h += static_cast<uint8_t>(*p), h += h << 10, h ^= h >> 6;
    h += h << 3, h ^= h >> 11;
    return h + (h << 15);
}
inline bool isOurs(uint32_t name) {
    bool r = false;
    AcquireSRWLockShared(&g_lock);
    for (const auto& p : g_pictures) r |= p.second.name == name;
    ReleaseSRWLockShared(&g_lock);
    return r;
}
inline uint32_t nameFor(uint32_t key) {
    AcquireSRWLockShared(&g_lock);
    const auto p = g_pictures.find(key);
    const uint32_t r = p != g_pictures.end() && p->second.texture ? p->second.name : 0;
    ReleaseSRWLockShared(&g_lock);
    return r;
}

// ---- The icon set -------------------------------------------------------------------------------------------------------------------------------------
// The loaded set, as the game's own lookup (0x3C2B660) finds it. +0x20 the names, sorted; +0x28 how many (twice, 16 bits); +0x30 their textures.
inline uint64_t iconSet() {
    const uint64_t b = reinterpret_cast<uint64_t>(g_base);
    const uint32_t buckets = get<uint32_t>(b + 0xAB42F20);
    if (!buckets) return 0;
    uint32_t i = get<uint32_t>(get<uint64_t>(b + 0xAB42F18) + 4 * (kBlips % buckets)), slot = 0x3FFFFF;
    for (int n = 0; i != 0xFFFFFFFF && n < 64; n++) {
        const uint64_t e = get<uint64_t>(b + 0xAB42F08) + 16ull * i;
        if (get<uint64_t>(e) == kBlips) { slot = get<uint32_t>(e + 8) & 0x3FFFFF; break; }
        i = get<uint32_t>(e + 12);
    }
    const uint64_t pool = b + 0xAB42E88;
    if (slot == 0x3FFFFF || !(get<uint8_t>(get<uint64_t>(pool + 0x60) + slot / 8) >> (slot & 7) & 1)) return 0;
    return get<uint64_t>(get<uint64_t>(pool + 0x38) + uint64_t(slot) * get<uint32_t>(pool + 0x40));
}

struct Set { uint64_t at = 0, names = 0, cells = 0; uint32_t count = 0; uint64_t ourNames = 0; } inline g_set;  // what the game had, and where ours are

inline void write64(uint64_t at, uint64_t v) { InterlockedExchange64(reinterpret_cast<volatile LONG64*>(at), static_cast<LONG64>(v)); }
inline void write32(uint64_t at, uint32_t v) { InterlockedExchange(reinterpret_cast<volatile LONG*>(at), static_cast<LONG>(v)); }

// True when the set is the one our pictures are in. When the game has loaded it anew, ours went with the old one.
inline bool setStillOurs() { return g_set.at && iconSet() == g_set.at && get<uint64_t>(g_set.at + 0x20) == g_set.ourNames; }

// Puts longer lists in place of the set's own: the game's icons and ours, sorted. The old lists stay where they are, a lookup may still be in them.
inline bool join() {
    const uint64_t d = iconSet();
    if (!d) return false;
    if (d != g_set.at || get<uint64_t>(d + 0x20) != g_set.ourNames) g_set = {d, get<uint64_t>(d + 0x20), get<uint64_t>(d + 0x30), get<uint32_t>(d + 0x28) & 0xFFFF, 0};
    std::vector<std::pair<uint32_t, uint64_t>> all;
    for (uint32_t i = 0; i < g_set.count; i++) all.push_back({get<uint32_t>(g_set.names + 4ull * i), get<uint64_t>(g_set.cells + 8ull * i)});
    if (all.size() < 100 || !std::is_sorted(all.begin(), all.end(), [](const auto& a, const auto& b) { return a.first < b.first; }) || !isTexture(all[0].second)) return logf("the icon set is not what was expected"), false;
    for (const auto& p : g_pictures) {
        if (!p.second.texture) continue;
        const auto at = std::lower_bound(all.begin(), all.end(), p.second.name, [](const auto& a, uint32_t n) { return a.first < n; });
        if (at != all.end() && at->first == p.second.name) return logf("a picture's name is taken"), false;
        all.insert(at, {p.second.name, p.second.texture});
    }
    auto* names = static_cast<uint32_t*>(VirtualAlloc(nullptr, all.size() * 12 + 16, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE));
    if (!names) return false;
    auto* cells = reinterpret_cast<uint64_t*>(names + (all.size() + 1) / 2 * 2);
    for (size_t i = 0; i < all.size(); i++) names[i] = all[i].first, cells[i] = all[i].second;
    const uint32_t n = static_cast<uint32_t>(all.size());
    write64(d + 0x30, reinterpret_cast<uint64_t>(cells)), write64(d + 0x20, reinterpret_cast<uint64_t>(names)), write32(d + 0x28, n | n << 16);  // the count last: never past the end of a list
    g_set.ourNames = reinterpret_cast<uint64_t>(names);
    return true;
}
inline void leave() {
    if (setStillOurs()) write32(g_set.at + 0x28, g_set.count | g_set.count << 16), write64(g_set.at + 0x20, g_set.names), write64(g_set.at + 0x30, g_set.cells);
    g_set = {};
}

// ---- The rows -----------------------------------------------------------------------------------------------------------------------------------------
// The app shows three lists: cars that are out, impounded, in the garage. While it fills them, its script holds the cars themselves as three lists too, the addresses
// side by side: out, garage, impounded. Every row has its number, counted through all three in the order of the screen, "Empty" rows too.
// A list: its kind, +8 its array, +0x10 how many. An array: +8 how many, +0x10 the size of one, its elements from +0x28. An element of a row list is a box, +8 the row.
struct Counters { std::atomic<uint32_t> rows{0}, given{0}, odd{0}, images{0}, grown{0}, alone{0}; } inline g_seen;
inline std::atomic<uint32_t> g_oddRow{0}, g_oddWhy{0};
inline std::atomic<double> g_searchMs{0};

// Script memory lies elsewhere under another runner (issue #1: larp-amd at 0x1A839C0000, vodka at 0x284000000). So an address counts when it is close to the page
// the game is adding a row to, which is script memory itself. Only the address is looked at, nothing is asked of Windows: a search tries thousands.
constexpr uint64_t kScriptSize = 0x10000000;
constexpr bool nearPage(uint64_t p, uint64_t page) { return p >= 0x10000 && !(p & 7) && (p > page ? p - page : page - p) < kScriptSize; }
static_assert(nearPage(0x1A839C31A8, 0x1A839C2E20) && nearPage(0x1A839CF510, 0x1A839C2E20) && nearPage(0x1A839C18F0, 0x1A839C2E20));  // larp-amd 4.7.3
static_assert(nearPage(0x280000000, 0x28FFFFFF8) && nearPage(0x28FFFFFF8, 0x280000000));  // all of what 0.1.0 took
static_assert(!nearPage(0, 0x1000) && !nearPage(0x284126F24, 0x284126F20) && !nearPage(0x7FF821020000, 0x284126F20) && !nearPage(0x1A839C31A8, 0x284126F20));
inline uint64_t g_page = 0;  // the page now being filled; row thread only
inline bool inScript(uint64_t p) { return nearPage(p, g_page); }
inline std::atomic<uint64_t> g_far[3];  // the first list turned down for its address: page, list, array; for the log

// The keys of a list of cars, and how many of them are the player's; false when it is no such list.
inline bool keysOf(uint64_t list, const std::vector<uint32_t>& ours, std::vector<uint32_t>& keys, uint32_t& known) {
    const uint64_t array = get<uint64_t>(list + 8);
    const uint32_t n = get<uint32_t>(list + 0x10);
    keys.clear();
    if (!n) return true;
    if (n > 1000 || !inScript(array) || get<uint32_t>(array + 0x10) != 0x40 || n > get<uint32_t>(array + 8)) return false;
    for (uint32_t i = 0; i < n; i++) {
        const uint32_t key = get<uint32_t>(array + 0x28 + 0x40ull * i + 0x34);
        known += std::find(ours.begin(), ours.end(), key) != ours.end();
        keys.push_back(key);
    }
    return true;
}

// How each page's rows were matched to cars, for the log: by the car lists found next to the page, by the order of the opening before, or not at all.
struct Found { std::atomic<uint32_t> atPage{0}, before{0}, none{0}; } inline g_found;

// 0 when the three are the car lists, otherwise why not. The addresses are looked at before anything is read there: a read elsewhere costs a fault, and
// faults are slow (reading first made a search take 866 ms, 2026-12-18 08:09).
// At least half of all the cars have to be the player's, counted over the three lists together: one strange car alone in its list, an impounded one
// whose look the game had dropped, cost all the others their pictures (Rune, 2026-12-26).
inline int listsAt(const uint64_t (&at)[3], const std::vector<uint32_t>& ours, std::vector<uint32_t>& out) {
    std::vector<uint32_t> garage, impounded;
    uint32_t known = 0;
    if (!inScript(at[0]) || !inScript(at[1]) || !inScript(at[2]) || at[0] == at[1] || at[1] == at[2] || at[0] == at[2]) return 1;
    const uint64_t kind = get<uint64_t>(at[0]);
    if (!kind || get<uint64_t>(at[1]) != kind || get<uint64_t>(at[2]) != kind) return 2;
    if (!keysOf(at[0], ours, out, known) || !keysOf(at[1], ours, garage, known) || !keysOf(at[2], ours, impounded, known)) return 3;
    const size_t all = out.size() + garage.size() + impounded.size();
    if (all == 0) return 4;
    if (known * size_t{2} < all) return 5;
    out.insert(out.end(), impounded.begin(), impounded.end()), out.insert(out.end(), garage.begin(), garage.end());
    return 0;
}

// Looks for three neighbouring addresses of car lists in the memory from `back` bytes before the page to `ahead` after it, nearest first. slot: where they lay.
inline bool scan(uint64_t field, uint32_t back, uint32_t ahead, const std::vector<uint32_t>& ours, std::vector<uint32_t>& out, uint64_t (&lists)[3], uint64_t& slot) {
    static std::vector<uint64_t> mem;
    const uint64_t end = (field & ~uint64_t{0xFFF}) + ahead, start = end - back - ahead;
    if (field < 0x10000 + uint64_t{back}) return false;
    mem.assign((back + ahead) / 8, 0);
    // A page that cannot be read stays 0. Read this way it costs no fault. Never VirtualQuery: it goes through the whole region, and the game's are huge
    // (these 33 pages stopped the game for a good part of 175 ms at each opening, the user, 2026-12-22).
    for (uint64_t p = start; p < end; p += 0x1000) {
        SIZE_T got = 0;
        uint8_t* const to = reinterpret_cast<uint8_t*>(mem.data()) + (p - start);
        if (!ReadProcessMemory(GetCurrentProcess(), reinterpret_cast<const void*>(p), to, 0x1000, &got) || got != 0x1000) memset(to, 0, 0x1000);
    }
    for (size_t i = mem.size() - 2; i-- > 0;) {
        const uint64_t at[3] = {mem[i], mem[i + 1], mem[i + 2]};
        if (listsAt(at, ours, out)) continue;
        lists[0] = at[0], lists[1] = at[1], lists[2] = at[2], slot = start + 8 * i;
        return true;
    }
    return false;
}

// The cars in the order of the screen. The script made its lists shortly before the page, so they lie a little before it; the nearest ones count.
// When they are not there, which was seen only when the app was opened again without the phone being closed, the order of the opening before is used:
// nothing can change the player's cars while the phone stays open (the user, 2026-12-18), and whatever does change them, ordering one, closes the phone,
// so the next opening finds its lists again. Nothing further is ever searched: a wider search cost up to 97 ms in one frame, and the plugin must never
// make the game stutter. A row whose kind of vehicle (its icon) is not the one it had then stays plain: never a wrong picture.
inline std::vector<uint32_t> g_lastOrder, g_lastKinds;  // the opening before: the cars by row, and each row's icon; row thread only
inline bool g_fromBefore = false;                     // the keys now in use are g_lastOrder
inline std::atomic<uint32_t> g_kindRow{0}, g_kindThen{0}, g_kindNow{0}, g_kindCar{0}, g_kindsDiffer{0};  // the last row left plain for its icon, for the log
inline SRWLOCK g_rowNoteLock = SRWLOCK_INIT;
inline std::string g_rowNote;  // every row left plain for its icon; logged by the script
inline std::atomic<bool> g_unknown{false};  // a car in the lists that we don't know to be the player's: the script looks through what they own again
inline std::vector<uint32_t> g_strange;     // those cars; under g_rowNoteLock
inline std::vector<uint32_t> carsOnScreen(uint64_t field) {
    // With the owned cars as last found: to walk through all the player owns takes 30 to 170 ms, and a registered car is looked for when it is registered.
    // A car is theirs by its record or by who owns it: the game can drop the look of one that stays registered.
    std::vector<uint32_t> ours = cars::ownedKeys(false), out;
    for (const cars::Car& c : cars::all(false))
        if (std::find(ours.begin(), ours.end(), c.key) == ours.end()) ours.push_back(c.key);
    uint64_t lists[3] = {}, slot = 0;
    // Opened again without the phone being closed, the page's field lies far from the lists; what it points to still lies by them.
    if (scan(field, 0x20000, 0x1000, ours, out, lists, slot) || scan(get<uint64_t>(field), 0x20000, 0x1000, ours, out, lists, slot)) {
        g_found.atPage++;
        for (const uint32_t key : out)
            if (key && std::find(ours.begin(), ours.end(), key) == ours.end()) {
                AcquireSRWLockExclusive(&g_rowNoteLock);
                if (std::find(g_strange.begin(), g_strange.end(), key) == g_strange.end()) g_strange.push_back(key);
                ReleaseSRWLockExclusive(&g_rowNoteLock);
                g_unknown = true;
            }
        // The icons are kept from rows matched earlier with the same order: a page's rows can come in more than one batch, each finding the lists anew
        // (2026-12-18 10:48: resetting them here lost the first two rows' icons, and those rows stayed plain on the next opening).
        if (out != g_lastOrder) g_lastOrder = out, g_lastKinds.assign(out.size(), 0);
        g_fromBefore = false;
        return out;
    }
    if (!g_lastOrder.empty()) {
        g_found.before++;
        g_fromBefore = true;
        return g_lastOrder;
    }
    g_found.none++;
    return {};
}

// One search for a page, not one for each of its rows: the rows of a page come within a moment, and a search that finds nothing would only be repeated.
inline std::vector<uint32_t> keysFor(uint64_t field) {
    static uint64_t lastField = 0;
    static ULONGLONG lastAt = 0;
    static std::vector<uint32_t> last;
    const ULONGLONG now = GetTickCount64();
    if (field == lastField && now - lastAt < 5000) return last;
    LARGE_INTEGER a, b, rate;
    QueryPerformanceCounter(&a), last = carsOnScreen(field), QueryPerformanceCounter(&b), QueryPerformanceFrequency(&rate);
    g_searchMs = (b.QuadPart - a.QuadPart) * 1000.0 / rate.QuadPart;
    lastField = field, lastAt = now;
    return last;
}

inline std::atomic<bool> g_lost{false};  // a row was built while our pictures are not in the icon set: the game loaded it anew

// A character without a car has a row that says "Empty". It has a number like the others, but no car in the lists: so the rows after it are one further than their cars.
inline std::vector<uint32_t> g_empty;  // the numbers of those rows on the page now being filled; row thread only
inline bool isEmpty(uint64_t row) { return !get<uint64_t>(row + 0x10) && !get<uint32_t>(row + 0x18) && get<uint32_t>(row + 0x30) == 1; }  // no name, no icon, switched off
inline uint32_t carAt(uint32_t number) { return number - static_cast<uint32_t>(std::count_if(g_empty.begin(), g_empty.end(), [&](uint32_t e) { return e < number; })); }

using RowAdded = void (*)(uint64_t, int);
inline RowAdded g_rowAdded = nullptr;
inline void dress(uint64_t field) {
    const uint64_t list = get<uint64_t>(field), array = get<uint64_t>(list + 8);
    const uint32_t n = get<uint32_t>(list + 0x10);
    g_page = field;
    if (list && array && n && n <= 1000 && (!inScript(list) || !inScript(array)) && !g_far[0]) g_far[1] = list, g_far[2] = array, g_far[0] = field;
    if (!inScript(list) || !inScript(array) || !n || n > 1000 || n > get<uint32_t>(array + 8) || get<uint32_t>(array + 0x10) != 8) return;
    std::vector<uint32_t> keys;
    for (uint32_t i = 0; i < n; i++) {
        const uint64_t row = get<uint64_t>(get<uint64_t>(array + 0x28 + 8ull * i) + 8);
        const uint32_t kind = get<uint32_t>(row + 0x18), number = get<uint32_t>(row + 8);
        if (inScript(row) && !number && n == 1) g_empty.clear();  // the first row of a page
        if (inScript(row) && number < 1000 && isEmpty(row) && std::find(g_empty.begin(), g_empty.end(), number) == g_empty.end()) g_empty.push_back(number);
        if (!inScript(row) || number >= 1000 || std::find(std::begin(kKinds), std::end(kKinds), kind) == std::end(kKinds)) continue;  // another app's, or done before
        if (g_set.at && !setStillOurs()) { g_lost = true; return; }  // a name nobody knows would leave the row empty
        if (keys.empty()) {
            keys = keysFor(field);
            if (keys.empty()) { g_seen.rows++, g_seen.odd++, g_oddRow = number, g_oddWhy = 0; return; }
        }
        g_seen.rows++;
        const uint32_t car = carAt(number);
        uint32_t key = car < keys.size() ? keys[car] : 0;
        if (key && !g_fromBefore) g_lastKinds[car] = kind;                      // remembered for a later opening
        if (key && g_fromBefore && g_lastKinds[car] != kind) {                 // not the row it was then
            g_kindRow = number, g_kindThen = g_lastKinds[car], g_kindNow = kind, g_kindCar = key, g_kindsDiffer++;
            AcquireSRWLockExclusive(&g_rowNoteLock);
            char t[120];
            snprintf(t, sizeof(t), " row %u car %08X icon then %08X now %08X;", number, key, g_lastKinds[car], kind);
            g_rowNote += t;
            ReleaseSRWLockExclusive(&g_rowNoteLock);
            key = 0;
        }
        const uint32_t name = key ? nameFor(key) : 0;
        if (!name) { g_seen.odd++, g_oddRow = number, g_oddWhy = key; continue; }
        const uint32_t look[2] = {name, kWhite};
        if (copy(reinterpret_cast<void*>(row + 0x18), look, 8)) g_seen.given++;
    }
}
inline void hkRowAdded(uint64_t field, int index) { dress(field), g_rowAdded(field, index); }

// ---- The size of a row --------------------------------------------------------------------------------------------------------------------------------
// An element of the interface: +0x40 its largest width, +0x48 width, +0x4C height, +0x60 and +0x64 how it sits (1 middle, 2 end), +0x70 its parent, +0x168 how many
// children, +0x170 the children. An image: +0x188 its icon set, +0x190 the icon.
inline uint64_t child(uint64_t e, uint32_t i) { return i < get<uint32_t>(e + 0x168) ? get<uint64_t>(get<uint64_t>(e + 0x170) + 8ull * i) : 0; }
constexpr float kPlain = 128, kPlainRow = 176, kPlainText = 592;
// How large the player wants the pictures, in percent (the ViceGarage app). Above 120 names as short as "Caracara 4x4" no longer fit (seen 2026-12-22).
constexpr int kLeast = 50, kMost = 120, kStep = 10, kSizes = (kMost - kLeast) / kStep + 1;
inline std::atomic<int> g_percent{100};
struct Sizes { float width, height, row, text; };
constexpr Sizes sizesAt(int percent) {
    const float w = static_cast<float>(kWidth * percent / 100), h = static_cast<float>(kHeight * percent / 100);
    return {w, h, h + 48 > kPlainRow ? h + 48 : kPlainRow, kPlainText + kPlain - w};
}
static_assert(sizesAt(100).width == kWidth && sizesAt(100).height == kHeight);
// Only what still is a value we know: the game's own or one of ours. The game keeps rows, so they can have the size of before the last change.
inline bool known(float now, float plain, float Sizes::*which) {
    if (now == plain) return true;
    for (int i = 0; i < kSizes; i++)
        if (now == sizesAt(kLeast + i * kStep).*which) return true;
    return false;
}

using ImageChanged = void (*)(uint64_t, const uint32_t*);
inline ImageChanged g_imageChanged = nullptr;
// The star ViceGarage puts on a favourite car's row: as the small sign of a row with a picture it is half as big, or it hides the car.
// A size the game uses for nothing itself, so that only what was made small here is made plain again.
constexpr uint32_t kStar = 0xF325A796;  // BLIP_EMOJI_STAR
constexpr float kStarSize = 66;
inline void star(uint64_t sign, bool pictured) {
    const bool small = pictured && get<uint32_t>(sign + 0x190) == kStar;
    const float from = small ? kPlain : kStarSize, to = small ? kStarSize : kPlain;  // only what still is one of the two sizes we know
    for (const uint32_t at : {0x48u, 0x4Cu})
        if (get<float>(sign + at) == from) copy(reinterpret_cast<void*>(sign + at), &to, 4);
}
inline void size(uint64_t image) {
    if (get<uint64_t>(image + 0x188) != kBlips) return;
    if (const uint64_t icons = get<uint64_t>(image + 0x70), first = icons ? child(icons, 0) : 0; first && first != image && child(icons, 1) == image && get<uint64_t>(first + 0x188) == kBlips)
        star(image, isOurs(get<uint32_t>(first + 0x190)));  // the small sign itself changed
    const bool ours = isOurs(get<uint32_t>(image + 0x190)), was = get<float>(image + 0x48) != kPlain && known(get<float>(image + 0x48), kPlain, &Sizes::width) && known(get<float>(image + 0x4C), kPlain, &Sizes::height);
    if (!ours && !was) return;
    g_seen.images++;
    const Sizes big = sizesAt(g_percent);
    const auto turn = [&](uint64_t e, uint32_t at, float plain, float Sizes::*which) {
        const float now = e ? get<float>(e + at) : 0, to = ours ? big.*which : plain;
        if (e && now != to && known(now, plain, which)) copy(reinterpret_cast<void*>(e + at), &to, 4);
    };
    turn(image, 0x48, kPlain, &Sizes::width), turn(image, 0x4C, kPlain, &Sizes::height);
    const uint64_t icons = get<uint64_t>(image + 0x70), line = icons ? get<uint64_t>(icons + 0x70) : 0, inner = line ? get<uint64_t>(line + 0x70) : 0, card = inner ? get<uint64_t>(inner + 0x70) : 0;
    if (!card) { g_seen.alone++; return; }
    if (const uint64_t badge = child(icons, 1); badge && badge != image) {  // the small sign over the icon goes into the corner
        const uint32_t sits[2] = {ours ? 2u : 1u, ours ? 2u : 1u};
        if (get<uint32_t>(badge + 0x60) <= 2 && get<uint32_t>(badge + 0x64) <= 2) copy(reinterpret_cast<void*>(badge + 0x60), sits, 8);
        if (get<uint64_t>(badge + 0x188) == kBlips) star(badge, ours);
    }
    turn(child(line, 1), 0x40, kPlainText, &Sizes::text), turn(card, 0x4C, kPlainRow, &Sizes::row);
    if (get<float>(card + 0x4C) == (ours ? big.row : kPlainRow)) g_seen.grown++;
}
inline void hkImageChanged(uint64_t image, const uint32_t* what) { size(image), g_imageChanged(image, what); }

inline bool install() {
    if (!codeIs(kRowCode) || !codeIs(kImageCode)) return logf("the app's code is not what was expected"), false;
    const char* why = host::hook(kRowAdded, reinterpret_cast<void*>(hkRowAdded), reinterpret_cast<void**>(&g_rowAdded));
    if (!why) why = host::hook(kImageChanged, reinterpret_cast<void*>(hkImageChanged), reinterpret_cast<void**>(&g_imageChanged));
    if (why) logf("the app could not be hooked: %s", why);
    return !why;
}
inline void uninstall() { host::unhook(), Sleep(50); }  // every hook of the plugin, the events' and the others too
}  // namespace app
