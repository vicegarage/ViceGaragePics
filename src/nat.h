// Calling the game's natives through whichever loader runs the plugin (src/host.h). The value types and the way arguments are
// laid out are ViceHook's (its sdk/inc/types.h and nativecaller.h, MIT): every argument and result is made of 8-byte cells, an
// entity is two, and so is a Vector3 (x and y in one cell, z in the next).
#pragma once
#include <cstdint>
#include <cstring>
#include <type_traits>
#include "host.h"

typedef uint64_t Any;   // one raw cell
typedef uint32_t Hash;  // a 32-bit name hash
typedef int BOOL;
#ifndef TRUE
#define TRUE 1
#define FALSE 0
#endif

#pragma pack(push, 1)
struct Entity {
    uint64_t a = 0, b = 0;
    bool valid() const { return a != 0 || b != 0; }
    bool operator==(const Entity& o) const { return a == o.a && b == o.b; }
    bool operator!=(const Entity& o) const { return !(*this == o); }
};
typedef Entity Ped;
typedef Entity Vehicle;
typedef Entity Object;
struct Vector3 {
    float x = 0, y = 0, z = 0;
    float _w = 0;  // the fourth lane of the game's 16-byte vector; not used
};
#pragma pack(pop)
static_assert(sizeof(Entity) == 16 && sizeof(Vector3) == 16, "two cells each");

namespace nat {
template <class T> void push(uint64_t* cells, int& n, const T& v) {
    static_assert(sizeof(T) <= 16, "an argument is one or two cells");
    if (n + 2 > 32) return;
    if constexpr (std::is_same_v<T, bool>) {
        cells[n++] = v ? 1 : 0;
    } else {
        uint64_t c[2] = {0, 0};
        std::memcpy(c, &v, sizeof(T));
        cells[n++] = c[0];
        if (sizeof(T) > 8) cells[n++] = c[1];
    }
}
template <class R, class... A> R invoke(uint64_t id, A... args) {
    uint64_t cells[32] = {}, gave[2] = {};
    int n = 0;
    (push(cells, n, args), ...);
    gave[0] = host::nativeN(id, cells, n, &gave[1]);
    if constexpr (std::is_same_v<R, bool>) {
        return (gave[0] & 0xFF) != 0;
    } else if constexpr (!std::is_void_v<R>) {
        static_assert(sizeof(R) <= 16, "a result is one or two cells");
        R out{};
        std::memcpy(&out, gave, sizeof(R));
        return out;
    }
}
}  // namespace nat
