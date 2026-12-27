// Smallest module for Birth by Sleep on Switch 2: one hook at the start of a function.
#include "nx2.h"
__attribute__((visibility("hidden"), aligned(16))) uint8_t moduleObject[0x400];    // for the console's loader; crt0.s points at it

#define FUNCTION 0x1D4C         // the Switch 2 address, from addresses.html

static uint64_t (*original)(uint64_t, uint64_t, uint64_t, uint64_t);
static volatile uint32_t times;

static uint64_t mine(uint64_t a, uint64_t b, uint64_t c, uint64_t d) {
    times++;
    return original(a, b, c, d);
}

__attribute__((visibility("hidden"))) void moduleInit(void) {
    if (nx2_start(4)) return;                                   // only in Birth by Sleep, and only this version
    if (nx2_hook(FUNCTION, (void*)mine, (void**)&original)) return;
}
