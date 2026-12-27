// The same script for Switch 1 and Switch 2. Build it with:  python build-both.py bbs script.c "My mod"
#include "both.h"

#define PLAYER AT(0xAAAAAAA, 0xBBBBBBB)     // made up: the variable's address on Switch 1 and on Switch 2 (addresses.html)

static void (*original)(void*, float);

static void on_frame(void* a, float time) {
    original(a, time);                      // the game's part first
    // Your script goes here, only once. For example:
    //   char* player = PTR(mod_base + PLAYER);
    //   if (player && INT(player + 0x31C) == 16) FLOAT(player + 0x1A8) = 1.15f;
}

__attribute__((visibility("hidden"))) void moduleInit(void) {
    if (mod_start(4)) return;               // 1 KH1, 3 KH2, 4 BBS
    EVERY_FRAME(on_frame, &original);
}
