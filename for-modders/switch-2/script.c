// A script for Birth by Sleep on Switch 2: runs something every frame, like _OnFrame in LuaBackend.
// For another game, change GAME and EVERY_FRAME (see "Scripts" in 7-switch-2.md).
#include "nx2.h"
__attribute__((visibility("hidden"), aligned(16))) uint8_t moduleObject[0x400];    // for the console's loader; crt0.s points at it

#define GAME        4               // 1 KH1, 3 KH2, 4 BBS
#define EVERY_FRAME 0x13900         // the game reads the controller here

#define BYTE(p)   (*(volatile uint8_t*)(p))
#define SHORT(p)  (*(volatile uint16_t*)(p))
#define INT(p)    (*(volatile uint32_t*)(p))
#define FLOAT(p)  (*(volatile float*)(p))
#define PTR(p)    (*(char* volatile*)(p))

static void (*original)(void*, float);

static void on_frame(void* a, float time) {
    original(a, time);              // the game's part first

    // Your script goes here. nx2_base is where the game is loaded, and the addresses are the Switch 2 ones. Made-up example:
    //
    //   char* player = PTR(nx2_base + 0xAAAAA8);
    //   if (player && INT(player + 0x31C) == 16) FLOAT(player + 0x1A8) = 1.15f;
}

__attribute__((visibility("hidden"))) void moduleInit(void) {
    if (nx2_start(GAME)) return;                                // another game of the collection, or another version
    nx2_hook(EVERY_FRAME, (void*)on_frame, (void**)&original);
}
