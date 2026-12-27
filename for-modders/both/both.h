// both.h - The same code for Switch 1 (Atmosphere) and Switch 2 (kaiHEN). Build it with build-both.py.
//
//   AT(s1, s2)                           the address for the console it is being built for
//   mod_start(game)                      0 = fine. game: 1 KH1, 3 KH2, 4 BBS
//   MOD_HOOK(s1, s2, mine, &original)    0 = fine. Write the two addresses as numbers: build-both.py reads them from here
//   EVERY_FRAME(mine, &original)         the same, on the function that reads the controller
//   mod_base                             where the game is loaded
//
// Call them only from moduleInit. Include it in ONE file only.
#pragma once
#include <stddef.h>
#include <stdint.h>

#define BYTE(p)   (*(volatile uint8_t*)(p))
#define SHORT(p)  (*(volatile uint16_t*)(p))
#define INT(p)    (*(volatile uint32_t*)(p))
#define LONG(p)   (*(volatile uint64_t*)(p))
#define FLOAT(p)  (*(volatile float*)(p))
#define PTR(p)    (*(char* volatile*)(p))

__attribute__((visibility("hidden"), aligned(16))) uint8_t moduleObject[0x400];    // for the console's loader; crt0.s points at it

#ifdef NX2      // ---------------------------------------------------------------- Switch 2: the module writes the hooks
#include "../switch-2/nx2.h"
#define AT(s1, s2) (s2)
#define mod_base nx2_base
#define mod_start(game) nx2_start(game)
#define MOD_HOOK(s1, s2, mine, original) nx2_hook(s2, (void*)(mine), (void**)(original))

#else           // ---------------------------------------------------------------- Switch 1: the .ips has the hooks, and the module fills in their slots
#include "hooks.inc"        // made by build-both.py: MOD_GAME, MOD_NNMAIN, MOD_CAVE, MOD_SLOTS, MOD_MARK and MOD_SITES
#define AT(s1, s2) (s1)
extern void nnMain(void);
static uintptr_t mod_base;
static int mod_start(int game) {
    static const char mark[17] = MOD_MARK;
    if (game != MOD_GAME) return -1;
    mod_base = (uintptr_t)&nnMain - MOD_NNMAIN;
    if (mod_base & 0xfff) { mod_base = 0; return -2; }
    for (int i = 0; i < 16; i++) if (((const volatile char*)mod_base)[MOD_CAVE + i] != mark[i]) { mod_base = 0; return -2; }    // no .ips, or it is from another build
    return 0;
}
static int mod_hook(uint32_t rva, void* mine, void** original) {
    static const uint32_t sites[] = {MOD_SITES 0};
    if (!mod_base) return -7;
    for (uint32_t i = 0; sites[i]; i++) if (sites[i] == rva) {
        void* volatile* slot = (void* volatile*)(mod_base + MOD_SLOTS + 8 * i);
        if (*slot) return -4;
        *original = (void*)(mod_base + MOD_CAVE + 16 + 24 * i + 16);
        __atomic_store_n(slot, mine, __ATOMIC_RELEASE);
        return 0;
    }
    return -5;
}
#define MOD_HOOK(s1, s2, mine, original) mod_hook(s1, (void*)(mine), (void**)(original))
#endif

#if defined(MOD_KH1)
#define EVERY_FRAME(mine, original) MOD_HOOK(0x190F70, 0x1985C0, mine, original)
#elif defined(MOD_KH2)
#define EVERY_FRAME(mine, original) MOD_HOOK(0x3087F8, 0x3193B0, mine, original)
#else
#define EVERY_FRAME(mine, original) MOD_HOOK(0x13360, 0x13900, mine, original)
#endif
