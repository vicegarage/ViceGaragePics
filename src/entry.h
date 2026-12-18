// How VISE starts a mod: it loads the .asi from its plugins folder and calls vise_plugin_init, later vise_plugin_shutdown. A mod
// says what it is in one Mod, and entry.cpp does the rest.
#pragma once
#include <windows.h>

namespace entry {
struct Mod {
    const char* name;
    const char* version;
    const char* (*start)();  // VISE is taken by now (host.h). Null, or why the mod stays off
    void (*stop)();          // VISE stops the mod
    void (*script)();        // the mod's script fiber
};
extern const Mod mod;  // each mod has one
HMODULE module();      // the mod's own file
}  // namespace entry
