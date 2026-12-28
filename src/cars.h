// The player's saved cars: how each one looks (the game keeps a record per car), and a copy of one with that look.
#pragma once
#include "camera.h"
#include <map>

namespace cars {
constexpr uint32_t kCount = 0xA4B9C2C, kRecords = 0xA4B9C30;
constexpr uint64_t kPictureVersion = 3;  // another number: every picture is made again

// What a look is made of, kept to say in the log which of it changed (2026-12-18: the pink Cheetah's look went back and forth between
// the saved record and the one the game writes while the car is used).
struct LookParts {
    uint32_t base = 0, second = 0;
    uint16_t seed = 0;
    std::vector<uint32_t> parts;
    char plate[9] = {};
    bool plated = false;
    uint32_t shop = 0;
};
// What ViceGarageBoats says about its boats (share.h): by the key of the look, a number for what was bought at Rub 'n' Tug. The game's record knows nothing of it.
inline SRWLOCK g_shopLock = SRWLOCK_INIT;
inline std::map<uint32_t, uint32_t> g_shop;
inline uint32_t shopOf(uint32_t key) {
    AcquireSRWLockShared(&g_shopLock);
    const auto at = g_shop.find(key);
    const uint32_t mark = at == g_shop.end() ? 0 : at->second;
    ReleaseSRWLockShared(&g_shopLock);
    return mark;
}
struct Car {
    uint32_t key = 0, base = 0;
    uint64_t look = 0;  // changes when the paint or a part does
    LookParts made;
};

#pragma pack(push, 1)
struct Saved {  // the start of the game's record
    uint32_t flags[4], key;
    uint16_t seed, pad16;
    uint32_t base, second, room, count;
    uint64_t parts;
    uint8_t pad30[0x30];
    uint8_t plate[8];
};
#pragma pack(pop)
static_assert(offsetof(Saved, key) == 0x10 && offsetof(Saved, base) == 0x18 && offsetof(Saved, count) == 0x24 && offsetof(Saved, parts) == 0x28 && offsetof(Saved, plate) == 0x60);

inline uint64_t mix(uint64_t h, const void* d, size_t n) {
    for (size_t i = 0; i < n; i++) h = (h ^ static_cast<const uint8_t*>(d)[i]) * 0x100000001B3ull;
    return h;
}

// The keys of the cars the player has registered. The game also keeps a record of the car they just happen to drive, so the records alone don't tell. Both characters'
// inventories are trees of items: +8 the children, +0x10 how many; an item with the car part at +0x48 is a car, its key at +0x68.
constexpr uint32_t kInventories = 0xA922BD8, kFindInventory = 0xB44D50, kItemFrom = 0x6396700, kItemTo = 0x6396B00, kCarPart = 0x655D0B0;
constexpr CodeSum kFindInventoryCode{kFindInventory, 12, 0xEDE0EA357F57C2F0ull};
inline void carsUnder(uint64_t item, int depth, int& left, std::vector<uint32_t>& keys) {
    const uint64_t b = reinterpret_cast<uint64_t>(g_base);
#pragma pack(push, 1)
    struct Item { uint64_t kind, children; uint16_t count; uint8_t pad[0x36]; uint64_t part; uint8_t pad2[0x18]; uint32_t key; } i{};
#pragma pack(pop)
    static_assert(offsetof(Item, part) == 0x48 && offsetof(Item, key) == 0x68);
    if (!item || item & 7 || depth > 8 || --left < 0) return;
    // The inventory's own slots are tried one by one and some hold plain numbers (issue #2); what hangs below an item is always an address.
    if (!depth && !readable(item, sizeof(i))) return;
    if (!copy(&i, reinterpret_cast<const void*>(item), sizeof(i)) || i.kind < b + kItemFrom || i.kind >= b + kItemTo) return;
    if (i.part == b + kCarPart) {
        if (i.key && std::find(keys.begin(), keys.end(), i.key) == keys.end()) keys.push_back(i.key);
        return;
    }
    for (uint32_t k = 0; i.children && k < i.count; k++) carsUnder(get<uint64_t>(i.children + 8ull * k), depth + 1, left, keys);
}
inline uint64_t inventory(int id) {
    const uint64_t all = get<uint64_t>(reinterpret_cast<uint64_t>(g_base) + kInventories);
    if (!all || !codeIs(kFindInventoryCode)) return 0;
    __try { return game<uint64_t>(kFindInventory, all, static_cast<uint32_t>(id)); } __except (EXCEPTION_EXECUTE_HANDLER) { return 0; }
}
inline std::vector<uint32_t> registered() {
    std::vector<uint32_t> keys;
    for (int id : {-1073741822, -1073741821}) {  // one per character
        const uint64_t at = inventory(id);
        int left = 20000;
        for (uint32_t o = 0x10; at && o < 0x148; o += 8) carsUnder(get<uint64_t>(at + o), 0, left, keys);
    }
    return keys;
}

// The registered cars' keys as last found. Walking both inventories costs about 45 ms on the script thread (issue #3), and the game stores a
// look about every 30 s, which cannot change who owns what. fresh: walk them again (the start, a loaded save, a car linked to its owner, the
// menu, the phone's lists); otherwise the kept keys, once there are any.
inline SRWLOCK g_ownedLock = SRWLOCK_INIT;
inline std::vector<uint32_t> g_owned;
inline bool g_ownedKnown = false;
inline std::vector<uint32_t> ownedKeys(bool fresh) {
    if (!fresh) {
        AcquireSRWLockShared(&g_ownedLock);
        const bool known = g_ownedKnown;
        std::vector<uint32_t> kept = g_owned;
        ReleaseSRWLockShared(&g_ownedLock);
        if (known) return kept;
    }
    std::vector<uint32_t> found = registered();
    AcquireSRWLockExclusive(&g_ownedLock);
    g_owned = found, g_ownedKnown = true;
    ReleaseSRWLockExclusive(&g_ownedLock);
    return found;
}

// Every registered car and how it looks now. A record that can't be read whole is left out.
inline std::vector<Car> all(bool freshOwners = true) {
    std::vector<Car> r;
    const uint64_t b = reinterpret_cast<uint64_t>(g_base);
    const uint32_t n = get<uint32_t>(b + kCount);
    const uint64_t list = get<uint64_t>(b + kRecords);
    if (!list || n > 1000) return r;
    const std::vector<uint32_t> owned = ownedKeys(freshOwners);
    std::vector<uint32_t> parts;
    for (uint32_t i = 0; i < n; i++) {
        const uint64_t at = get<uint64_t>(list + 8ull * i);
        Saved s{};
        if (!at || !copy(&s, reinterpret_cast<const void*>(at), sizeof(s)) || !s.key || std::find(owned.begin(), owned.end(), s.key) == owned.end() || !s.base || !s.count || s.count > 4000) continue;
        parts.assign(s.count, 0);
        if (!copy(parts.data(), reinterpret_cast<const void*>(s.parts), s.count * 4ull)) continue;
        const uint16_t seed = s.seed & 0x7FFF;
        uint64_t h = mix(0xCBF29CE484222325ull, &kPictureVersion, 8);
        h = mix(mix(mix(h, &s.base, 8), &seed, 2), parts.data(), s.count * 4ull);
        const uint32_t shop = shopOf(s.key);
        if (shop) h = mix(h, &shop, 4);  // none: the look is what it always was, and so is its picture's file
        for (uint8_t& c : s.plate) if (!c) c = ' ';  // the same plate comes with a space or with nothing at its end
        // The plate is not part of the look (the user, 2026-12-18): the game gave the orange truck a new plate now and then, and each one asked for a picture,
        // in which a plate can hardly be read anyway. It is still kept, for the log.
        Car c{s.key, s.base, h};
        c.made.base = s.base, c.made.second = s.second, c.made.seed = seed, c.made.shop = shop, c.made.parts = parts, c.made.plated = (s.flags[0] & 2) != 0;
        memcpy(c.made.plate, s.plate, 8);
        r.push_back(std::move(c));
    }
    return r;
}

// ---- A copy of a saved car, made the way the game's own delivery makes it: a preset out of the record, the create call, then the look.
// The create call hands back a task, which has to be held until it is done. Works like ViceHook's spawnVehicle, which only takes a model.
constexpr uint32_t kPin = 0x381A110, kUnpin = 0x205D410, kObjectOf = 0xD35050, kApplyLook = 0x24EF550;
constexpr uint64_t kVehicleTask = 0xB160382E3F59FF92ull, kCreate = 0xE964952958DEF7B3ull;
constexpr uint64_t kObjectTask = 0x5A67CA801EB43EC7ull, kCreateObject = 0xB5D931480F975EE7ull;
constexpr CodeSum kApplyCode{kApplyLook, 9, 0xF5E12305F06F41BAull}, kObjectCode{kObjectOf, 6, 0xC2BEDC9BE76D419Cull};

inline uint64_t program() {
    __try {
        const uint64_t block = camera::threadBlock(), context = block ? get<uint64_t>(block + 0x1478) : 0;
        if (!context) return 0;
        return reinterpret_cast<uint64_t (*)(uint64_t)>(get<uint64_t>(get<uint64_t>(context) + 0x20))(context);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return 0;
    }
}
// The number this script program has for a kind of task (a vehicle or an object being made).
inline uint32_t token(uint64_t kind = kVehicleTask) {
    const uint64_t p = program();
    static uint64_t knownFors[2] = {};
    static uint32_t knowns[2] = {};
    uint64_t& knownFor = knownFors[kind == kVehicleTask];
    uint32_t& known = knowns[kind == kVehicleTask];
    if (p && p == knownFor) return known;
    const uint32_t n = p ? get<uint32_t>(p + 0x144) : 0;
    const uint64_t table = p ? get<uint64_t>(p + 0x148) : 0;
    for (uint32_t i = 0; i < n && i < 64; i++) {
        struct Range { uint64_t module, x; uint32_t first, end; };
        const Range r = get<Range>(table + 24ull * i);
        const uint64_t records = get<uint64_t>(r.module + 0x30);
        if (!records || r.end < r.first || r.end - r.first > 200000) continue;
        for (uint32_t k = r.first; k < r.end; k++)
            if (get<uint64_t>(records + (k - r.first) * 136ull + 0x10) == kind) return knownFor = p, known = k;
    }
    return 0;
}
inline uint64_t held(uint32_t handle) {
    const uint64_t context = get<uint64_t>(camera::threadBlock() + 0x1470);
    if (!context) return 0;
    return get<uint64_t>(get<uint64_t>(context + 0x1610) + (handle >> 4 & 0xFFFFFF) * uint64_t{get<uint32_t>(context + 0x161C)}) & 0x00FFFFFFFFFFFFFFull;
}
inline bool callTwo(uint32_t rva, void* a, void* b) {
    __try { game<void>(rva, a, b); return true; } __except (EXCEPTION_EXECUTE_HANDLER) { return false; }
}
inline int applyLook(const Entity* e, uint32_t key) {
    alignas(16) uint8_t reference[16];
    memcpy(reference, e, 16);
    __try {
        const uint64_t object = game<uint64_t>(kObjectOf, static_cast<void*>(reference));
        if (!object) return -1;
        return game<uint32_t>(kApplyLook, object, key, uint8_t{0}, 3u) & 0xFF;  // 3: without damage and dirt
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return -2;
    }
}

// A preset is how the game is told to make "this saved car". There are only 8, for the game's own deliveries too, so each is given back at once:
// with all of them taken no saved car could be made any more until the game is restarted (2026-12-17).
constexpr uint32_t kPresetBack = 0x32E87B0, kPresetCount = 0xA4A03C4, kPresets = 0xA4A03C8;
constexpr CodeSum kPresetCode{kPresetBack, 10, 0x38F7A285376E1FBEull};
inline int presets() { return static_cast<int>(get<uint32_t>(reinterpret_cast<uint64_t>(g_base) + kPresetCount)); }  // 8, or more: ViceGarage adds some
inline int presetsTaken() {
    const uint64_t b = reinterpret_cast<uint64_t>(g_base), list = get<uint64_t>(b + kPresets);
    int n = 0;
    for (uint32_t i = 0; i < get<uint32_t>(b + kPresetCount) && i < 1024; i++) n += get<uint8_t>(list + 16ull * i + 8) != 0;
    return n;
}
struct Preset {
    uint32_t id = 0;
    explicit Preset(uint32_t key) : id(nat::invoke<Hash>(0x07F708582FFBA237ull, static_cast<int>(key), 0, 0)) {}
    ~Preset() { if (id) game<void>(kPresetBack, id); }
    Preset(const Preset&) = delete;
};

inline bool spawn(const Car& car, const Vector3& at, float heading, Vehicle* out) {
    if (!codeIs(kApplyCode) || !codeIs(kObjectCode) || !codeIs(kPresetCode)) return logf("the game's code for looks is not what was expected"), false;
    const uint32_t type = token();
    const Preset held_(type ? car.key : 0);
    uint64_t preset = held_.id;
    if (!type || !preset) {
        logf("car %08X: no %s (presets taken: %d of %d)", car.key, type ? "preset" : "task type", presetsTaken(), presets());
        return false;
    }
    uint64_t cells[14] = {preset, 0, 0, 0xFFFFFFFF00000000ull};
    memcpy(&cells[4], &at, 12), memcpy(&cells[6], &heading, 4);
    cells[7] = 0xFFFFFFFF00010000ull, cells[8] = 0x1010000000000ull, cells[9] = 1, cells[10] = 0xBF80000000000000ull, cells[13] = type;
    const uint64_t task = host::nativeN(kCreate, cells, 14);
    uint64_t holder[4] = {};
    if (!task || !callTwo(kPin, holder, reinterpret_cast<void*>(task)) || !static_cast<uint32_t>(holder[0])) return logf("car %08X: the game gave no task", car.key), false;
    struct Task { uint64_t a, b, status, c, error; Entity made; } t{};
    for (int i = 0; i < 400; i++, camera::frame()) {
        const uint64_t now = held(static_cast<uint32_t>(holder[0]));
        if (!now || !copy(&t, reinterpret_cast<const void*>(now), sizeof(t)) || (t.status >> 16 & 0xFF) != 5) continue;
        callTwo(kUnpin, holder, nullptr);
        if (t.error || !t.made.valid()) return logf("car %08X: the game refused it", car.key), false;
        memcpy(out, &t.made, sizeof(Entity));
        const int look = applyLook(out, car.key);
        // The game makes each copy with some dirt, more or less by chance (0.27 to 0.71 of 1 seen, 2026-12-28), whatever the look says. Off, as in the car wash. Only the copy.
        VEHICLE::SET_VEHICLE_DIRT_LEVEL(*out, 0.0f), VEHICLE::_SET_INTERIOR_DIRT_LEVEL(*out, 0.0f), VEHICLE::_RESET_ALL_VEHICLE_DIRT(*out);
        logf("car %08X (base %08X): preset %08X, look applied: %d", car.key, car.base, static_cast<uint32_t>(preset), look);
        return true;
    }
    return logf("car %08X: not there after 400 frames", car.key), false;
}

// An object of a model, made as ViceHook's spawnObject makes one (its src/spawn.cpp, MIT), so that it is the same under either loader:
// the create call with this program's number for an object task, the task held until it is done, the object out of it.
// The cells are the game's own: model, position, false, true, (unread), false, false, 0, cancel token, the task's number.
inline bool spawnObject(uint64_t model, const Vector3& at, Object* out) {
    *out = Object{};
    const uint32_t type = token(kObjectTask);
    if (!type) return logf("object %016llX: no task type", model), false;
    uint64_t cells[11] = {model, 0, 0, 0, 1, 0, 0, 0, 0, 0, type};
    memcpy(&cells[1], &at, 16);
    const uint64_t task = host::nativeN(kCreateObject, cells, 11);
    uint64_t holder[4] = {};
    if (!task || !callTwo(kPin, holder, reinterpret_cast<void*>(task)) || !static_cast<uint32_t>(holder[0])) return logf("object %016llX: the game gave no task", model), false;
    struct Task { uint64_t a, b, status, c, error; Entity made; } t{};
    for (int i = 0; i < 300; i++, host::wait(0)) {
        const uint64_t now = held(static_cast<uint32_t>(holder[0]));
        if (!now || !copy(&t, reinterpret_cast<const void*>(now), sizeof(t)) || (t.status >> 16 & 0xFF) != 5) continue;
        callTwo(kUnpin, holder, nullptr);  // only once it is done: letting go of a running task spoils the game's memory
        if (t.error || !t.made.valid()) return logf("object %016llX: the game refused it", model), false;
        memcpy(out, &t.made, sizeof(Entity));
        return true;
    }
    return logf("object %016llX: not there after 300 frames", model), false;  // the task stays held: see above
}
}  // namespace cars
