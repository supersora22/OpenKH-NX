// nx2.h - Hooks and code changes inside a game of KH HD 1.5+2.5 on Switch 2 (kaiHEN).
//
// On Switch 1 the game's code can't be written, so everything goes through an .ips. kaiHEN has a command that lets a module write in the
// code of its own process (KaihenRoCommand_WriteCode, 65018), so here a hook is set as on PC, without an .ips.
//
//   int  nx2_start(int program);                                   0 = fine. program: 1 KH1, 3 KH2, 4 BBS
//   int  nx2_write(uint64_t rva, const void* old, const void* now, uint32_t bytes);
//   int  nx2_hook(uint64_t rva, void* mine, void** original);
//   int  nx2_gate(uint64_t rva, void* mine);                       a fixed address inside main that leads to one of your functions
//   uintptr_t nx2_base;                                            where `main` is loaded
//
// They all return 0 if it went well. Always check it: if something doesn't match, nothing is written.
// Call them only from the module's start function (-init), before the game runs and from a single thread.
// Include it in ONE .c/.cpp only. It needs no C library. Build with -ffixed-x18.
#pragma once
#include <stddef.h>
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif

#ifndef NX2_MAX_HOOKS
#define NX2_MAX_HOOKS 256
#endif

// Our errors. Any other value is a console code (0x35c: the old bytes don't match)
enum { NX2_OTHER_GAME = -1, NX2_OTHER_VERSION = -2, NX2_NO_KAIHEN = -3, NX2_NO_ROOM = -4, NX2_CANT_MOVE = -5, NX2_TOO_FAR = -6, NX2_NOT_STARTED = -7, NX2_READ_ONLY = -8 };

extern void nnMain(void);
extern uint32_t nx2_smInit(void) __asm__("_ZN2nn2sm10InitializeEv");
extern void nx2_smFini(void) __asm__("_ZN2nn2sm8FinalizeEv");
extern uint32_t nx2_smGet(uint32_t*, const char*, size_t) __asm__("_ZN2nn2sm16GetServiceHandleEPNS_3svc6HandleEPKcm");

typedef struct { int program; uint32_t nnmain, note, cave, end; uint8_t id[8]; } Nx2Game;
// note: where its build ID is. cave..end: zeros at the end of the code, room for the jumps
static const Nx2Game nx2_games[] = {
    {4, 0x3c0530, 0x625a64, 0x4e73c0, 0x4e8000, {0x4f, 0x4a, 0x75, 0x0d, 0xf8, 0xfe, 0xdc, 0xd9}},
    {1, 0x11570, 0x3e38ac, 0x300dd0, 0x301000, {0x2c, 0x53, 0x9d, 0x75, 0x4f, 0x01, 0x3c, 0xa2}},
    {3, 0xe70, 0x5534fc, 0x419eb0, 0x41a000, {0xd3, 0xa7, 0xe0, 0x6c, 0x2b, 0xef, 0xd7, 0x3d}},
};
static const Nx2Game* nx2_game;
uintptr_t nx2_base;
static uint32_t nx2_ro;

#define NX2_LOCAL static __attribute__((noinline))

NX2_LOCAL uint32_t nx2_svcInfo(uint64_t* out, uint32_t type) {
    register uint64_t x0 __asm__("x0"); register uint64_t x1 __asm__("x1") = type; register uint64_t x2 __asm__("x2") = 0xffff8001; register uint64_t x3 __asm__("x3") = 0;
    __asm__ volatile("svc 0x29" : "=r"(x0), "+r"(x1) : "r"(x2), "r"(x3) : "memory", "cc", "x4", "x5", "x6", "x7", "x8", "x9", "x10", "x11", "x12", "x13", "x14", "x15", "x16", "x17");
    *out = x1;
    return (uint32_t)x0;
}
NX2_LOCAL uint32_t nx2_svcSend(uint32_t h) {
    register uint64_t x0 __asm__("x0") = h;
    __asm__ volatile("svc 0x21" : "+r"(x0) : : "memory", "cc", "x1", "x2", "x3", "x4", "x5", "x6", "x7", "x8", "x9", "x10", "x11", "x12", "x13", "x14", "x15", "x16", "x17");
    return (uint32_t)x0;
}

// Request to ldr:ro: always with the PID; optionally with the process and two input buffers
NX2_LOCAL uint32_t nx2_ipc(uint32_t cmd, uint64_t arg, int process, const void* a, size_t na, const void* b, size_t nb, uint64_t* out) {
    volatile uint32_t* m; uint32_t p = 0;
    __asm__("mrs %0, tpidrro_el0" : "=r"(m));
    for (int i = 0; i < 64; i++) m[i] = 0;
    const uint32_t buffers = a ? 2 : 0;
    m[p++] = 4 | buffers << 20;
    p++;
    m[p++] = 1 | (process ? 1u << 1 : 0);
    p += 2;                                     // the console puts the PID here
    if (process) m[p++] = 0xffff8001;
    for (uint32_t i = 0; i < buffers; i++) {
        const uint64_t at = (uint64_t)(i ? b : a), n = i ? nb : na;
        m[p++] = (uint32_t)n;
        m[p++] = (uint32_t)at;
        m[p++] = (uint32_t)(at >> 36 & 7) << 2 | (uint32_t)(n >> 32 & 15) << 24 | (uint32_t)(at >> 32 & 15) << 28;
    }
    const uint32_t data = p;
    p = (p + 3) & ~3u;
    m[p] = 0x49434653; m[p + 2] = cmd;          // SFCI
    m[p + 6] = (uint32_t)arg; m[p + 7] = (uint32_t)(arg >> 32);
    (void)data;
    m[1] = (16 + 16 + 16) / 4 | 1u << 31;
    uint32_t rc = nx2_svcSend(nx2_ro);
    if (rc) return rc;
    p = 2;
    if (m[1] >> 31) { const uint32_t s = m[p++]; p += (s & 1) * 2 + (s >> 1 & 15) + (s >> 5 & 15); }
    p = (p + 3) & ~3u;
    if (m[p] != 0x4f434653) return 0x1a80a;     // SFCO
    if (out) *out = m[p + 4] | (uint64_t)m[p + 5] << 32;
    return m[p + 2];
}

typedef struct { uint64_t address; uint32_t size, flags; } Nx2Range;

int nx2_start(int program) {
    uint64_t id = 0;
    if (nx2_ro) return nx2_game->program == program ? 0 : NX2_OTHER_GAME;
    if (nx2_svcInfo(&id, 18) || id != 0x0400B08022A58000ull + (uint64_t)program) return NX2_OTHER_GAME;    // the three games load the same modules
    for (size_t i = 0; i < sizeof nx2_games / sizeof *nx2_games; i++) if (nx2_games[i].program == program) nx2_game = &nx2_games[i];
    if (!nx2_game) return NX2_OTHER_GAME;
    nx2_base = (uintptr_t)&nnMain - nx2_game->nnmain;
    if (nx2_base & 0xfff) return NX2_OTHER_VERSION;
    for (int i = 0; i < 8; i++) if (((const volatile uint8_t*)nx2_base)[nx2_game->note + i] != nx2_game->id[i]) return NX2_OTHER_VERSION;
    uint32_t h = 0, rc = nx2_smInit();
    if (rc) return (int)rc;
    rc = nx2_smGet(&h, "ldr:ro", 6);
    nx2_smFini();
    if (rc) return (int)rc;
    nx2_ro = h;
    rc = nx2_ipc(65019, 0, 1, 0, 0, 0, 0, 0);   // AttachProcess: binds the session to this process. It stays open
    if (rc) { nx2_ro = 0; return NX2_NO_KAIHEN; }
    return 0;
}

NX2_LOCAL int nx2_send(const Nx2Range* r, size_t n, const uint8_t* data, size_t bytes) {
    uint64_t written = 0;
    if (!nx2_ro) return NX2_NOT_STARTED;
    const uint32_t rc = nx2_ipc(65018, n, 0, r, n * sizeof *r, data, bytes, &written);
    return rc ? (int)rc : written == n ? 0 : NX2_NO_KAIHEN;
}

// What the memory at `a` is: 1 the process can write it, 0 it is code or constants (kaiHEN writes it), -1 neither
NX2_LOCAL int nx2_kind(uintptr_t a, uint32_t bytes) {
    struct { uint64_t addr, size; uint32_t type, attr, perm, x[3]; } m;
    register uint64_t x0 __asm__("x0") = (uint64_t)&m; register uint64_t x1 __asm__("x1"); register uint64_t x2 __asm__("x2") = a;
    __asm__ volatile("svc 0x06" : "+r"(x0), "=r"(x1), "+r"(x2) : : "memory", "cc", "x3", "x4", "x5", "x6", "x7", "x8", "x9", "x10", "x11", "x12", "x13", "x14", "x15", "x16", "x17");
    if ((uint32_t)x0 || a + bytes > m.addr + m.size) return -1;
    if ((m.perm & 3) == 3) return 1;
    return (m.type & 0xff) == 3 || (m.type & 0xff) == 8 ? 0 : -1;
}

// Changes bytes of the game: code, constants or data. Up to 4096 at once, without crossing from one segment to another.
// kaiHEN only writes code and constants; the normal data can be written directly, and this does it.
// `old` can be 0 to skip the check, but don't do it.
int nx2_write(uint64_t rva, const void* old, const void* now, uint32_t bytes) {
    static uint8_t d[0x2000];
    if (!bytes || bytes > 0x1000) return NX2_CANT_MOVE;
    if (!nx2_ro) return NX2_NOT_STARTED;
    const int kind = nx2_kind(nx2_base + rva, bytes);
    if (kind < 0) return NX2_READ_ONLY;
    if (kind) {
        volatile uint8_t* at = (volatile uint8_t*)(nx2_base + rva);
        if (old) for (uint32_t i = 0; i < bytes; i++) if (at[i] != ((const uint8_t*)old)[i]) return 0x35c;
        for (uint32_t i = 0; i < bytes; i++) at[i] = ((const uint8_t*)now)[i];
        return 0;
    }
    const Nx2Range r = {nx2_base + rva, bytes, old ? 1u : 0u};
    uint32_t n = 0;
    if (old) for (uint32_t i = 0; i < bytes; i++) d[n++] = ((const uint8_t*)old)[i];
    for (uint32_t i = 0; i < bytes; i++) d[n++] = ((const uint8_t*)now)[i];
    return nx2_send(&r, 1, d, n);
}

// Executable room in the module itself for the instruction taken from each function: 6 words per hook
__attribute__((used, section(".text.nx2"), aligned(16))) const uint32_t nx2_exits[NX2_MAX_HOOKS][6] = {{0}};
static uint32_t nx2_used;

static int nx2_jump(uint32_t* c, uintptr_t from, uintptr_t a) {      // adrp x16; add x16; br x16
    const int64_t page = (int64_t)(a >> 12) - (int64_t)(from >> 12);
    if (page < -(1 << 20) || page >= (1 << 20)) return NX2_TOO_FAR;
    c[0] = 0x90000010u | ((uint32_t)page & 3) << 29 | ((uint32_t)(page >> 2) & 0x7ffff) << 5;
    c[1] = 0x91000210u | (uint32_t)(a & 0xfff) << 10;
    c[2] = 0xd61f0200u;
    return 0;
}

// One of your functions at a fixed address inside main. It takes 12 bytes of the cave.
// Hooks fill it from the start, so begin at the end: end - 12, end - 24...
int nx2_gate(uint64_t rva, void* mine) {
    static const uint32_t zeros[3] = {0};
    uint32_t c[3];
    if (!nx2_ro) return NX2_NOT_STARTED;
    if ((rva & 3) || rva < nx2_game->cave || rva + 12 > nx2_game->end) return NX2_NO_ROOM;
    const int e = nx2_jump(c, nx2_base + rva, (uintptr_t)mine);
    return e ? e : nx2_write(rva, zeros, c, 12);
}

static int64_t nx2_sx(uint64_t v, int b) { return (int64_t)(v << (64 - b)) >> (64 - b); }

// The function (or the `bl` call) at `rva` goes through `mine`. *original is how to call what was there.
//   start of a function    entry -> b cave -> mine;   original = the instruction taken + back to rva + 4
//   a bl/b instruction     the same bl/b, to mine;    original = where it called
// A second hook on the same place goes before the first one, and its original is the first one.
int nx2_hook(uint64_t rva, void* mine, void** original) {
    if (!nx2_ro) return NX2_NOT_STARTED;
    const uintptr_t at = nx2_base + rva, me = (uintptr_t)mine;
    const uint32_t w = *(const volatile uint32_t*)at;
    static uint8_t d[128];
    Nx2Range r[3];
    size_t n = 0, k = 0;
    #define NX2_PUT(to, q, was, now) do { r[k].address = (to); r[k].size = (q) * 4; r[k].flags = 1; k++; \
        for (size_t z = 0; z < (size_t)(q) * 4; z++) { d[n + z] = ((const uint8_t*)(was))[z]; d[n + (q) * 4 + z] = ((const uint8_t*)(now))[z]; } \
        n += (size_t)(q) * 8; } while (0)

    // Three free instructions at the end of main's code. The module is over 128 MB away: a direct branch doesn't reach
    uintptr_t h = 0;
    for (uintptr_t p = nx2_base + nx2_game->cave; p + 12 <= nx2_base + nx2_game->end && !h; p += 12) {
        const volatile uint32_t* q = (const volatile uint32_t*)p;
        if (!q[0] && !q[1] && !q[2]) h = p;
    }
    if (!h) return NX2_NO_ROOM;
    static const uint32_t zeros[6] = {0};
    uint32_t jump[3];
    const int far = nx2_jump(jump, h, me);
    if (far) return far;
    NX2_PUT(h, 3, zeros, jump);

    void* orig;
    const uint32_t op = w >> 26;
    if (op == 0x05 || op == 0x25) orig = (void*)(at + (uintptr_t)(nx2_sx(w & 0x3ffffff, 26) * 4));                      // b, bl
    else {
        // depends on its place and can't be moved: b.cond, cbz, tbz, ldr literal
        if ((w & 0xff000000) == 0x54000000 || (w & 0x7e000000) == 0x34000000 || (w & 0x7e000000) == 0x36000000 || (w & 0x3b000000) == 0x18000000) return NX2_CANT_MOVE;
        if (nx2_used == NX2_MAX_HOOKS) return NX2_NO_ROOM;
        const uint32_t* s = nx2_exits[nx2_used];
        const uint64_t back = at + 4;
        uint32_t c[6];
        if ((w & 0x1f000000) == 0x10000000) {                                                                          // adr, adrp: the result, already worked out
            const int64_t im = nx2_sx((w >> 5 & 0x7ffff) << 2 | (w >> 29 & 3), 21);
            const uint64_t v = w >> 31 ? (at & ~0xfffull) + (uint64_t)(im * 4096) : at + (uint64_t)im;
            static uint64_t values[NX2_MAX_HOOKS][2];
            values[nx2_used][0] = v; values[nx2_used][1] = back;
            const uintptr_t t = (uintptr_t)values[nx2_used];
            const int64_t pg = (int64_t)(t >> 12) - (int64_t)((uintptr_t)s >> 12);
            c[0] = 0x90000011u | ((uint32_t)pg & 3) << 29 | ((uint32_t)(pg >> 2) & 0x7ffff) << 5;                       // adrp x17, values
            c[1] = 0x91000231u | (uint32_t)(t & 0xfff) << 10;                                                          // add x17, x17,
            c[2] = 0xf9400220u | (w & 31);                                                                             // ldr xN, [x17]
            c[3] = 0xf9400631u; c[4] = 0xd61f0220u; c[5] = 0xd503201fu;                                                // ldr x17, [x17, 8]; br x17
        } else {
            c[0] = w; c[1] = 0x58000071u; c[2] = 0xd61f0220u; c[3] = 0xd503201fu;                                      // ldr x17, .+12; br x17
            c[4] = (uint32_t)back; c[5] = (uint32_t)(back >> 32);
        }
        NX2_PUT((uintptr_t)s, 6, zeros, c);
        orig = (void*)s;
    }
    const uint32_t b = (op == 0x25 ? 0x94000000u : 0x14000000u) | ((uint32_t)((int64_t)(h - at) >> 2) & 0x3ffffff);
    NX2_PUT(at, 1, &w, &b);
    // The original is set before anyone can get into `mine`
    void* old = original ? *original : 0;
    if (original) *original = orig;
    const int rc = nx2_send(r, k, d, n);
    if (rc) { if (original) *original = old; }
    else if (op != 0x05 && op != 0x25) nx2_used++;
    return rc;
    #undef NX2_PUT
}

#ifdef __cplusplus
}
#endif
