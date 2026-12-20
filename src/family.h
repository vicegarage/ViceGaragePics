// The "ViceGarage" entry in the game's pause menu, shared by all mods of the ViceGarage family. Every one of them has this same file and
// family.cpp. The mod that starts first makes the entry; the others hand it their section. When it is taken out, another one takes over.
// The layout of Row, Section and what they share is an agreement between mods of different ages: it stays as it is. A change of any of
// them needs another name for the shared memory (family.cpp), and so an entry of its own.
#pragma once
#include <cstdint>

namespace family {

enum Key : int32_t { kNone, kUp, kDown, kLeft, kRight, kSelect, kBack };
enum : uint32_t { kCanSelect = 1, kCanChange = 2 };  // what a row does: something on Select, another value on Left and Right

struct Row {
    uint32_t size, does;
    char label[64], state[48], value[32];  // left, middle and right on the line
    char note[200];                        // under the list while the row has the focus
    char select[48];                       // what Select does, in a few words
    char ask[200];                         // the question before Select does it, empty for none
};
struct Section {
    uint32_t size;
    int32_t order;  // the smaller, the higher up
    char name[32], version[24];
    // Called from the threads that draw and that bring the keys, never from the mod's script. row is the number in this section.
    int32_t (*rows)(Row* out, int32_t room);
    void (*press)(int32_t row, int32_t key);  // kLeft, kRight or kSelect, the question answered with yes
};

void join(Section* mine);  // once, at the start. Stays where it is until leave
void keep();               // from the mod's script, every frame
void leave();              // before the mod is unloaded

// ---- the page without its looks ----
struct Page {
    int32_t at = 0;       // the row with the focus, over all sections
    bool asking = false, yes = false;
    enum Does { nothing, press, close };
    // The player's key, with the rows there are. press: that key goes to the row at the focus.
    Does key(Key k, const Row* rows, int32_t count);
};

// Where the list goes: each row with its gap is pitch high, and all of it is moved up by so much. headsAbove: the sections' titles down to
// the row at the focus, its own included. Rows get lower first; when they are as low as can be read, the list follows the focus.
constexpr float kTitle = 38, kGap = 24, kHighest = 58, kLowest = 40;  // a section's title, the room between two sections, a row
struct Lay { float pitch, up, high; };                                // high: the whole list
Lay lay(int32_t rows, int32_t heads, int32_t headsAbove, int32_t at, float room);

}  // namespace family
