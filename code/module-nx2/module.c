// Module of OpenKH-NX for Switch 2 (kaiHEN). Each game of the native collection loads it (exefs/subsdk9).
//
// - It gives the game the files the app built and the loose files of the mods. kaiHEN's LayeredFS doesn't do it in
//   this collection, because it uses the files of the collection's menu as the base for every game.
// - It copies to the SD card the original files the app asks for: homebrew isn't allowed to read them.
//
// It doesn't change the game's code: it points the links that the game's modules have to nn::fs's functions at the
// ones below. If anything fails, the game goes on with its own files.
// On the card, /switch/openkh-nx2/games/<game>/ has:
//   need.bin               the app's request: "OKNXNEED", number of whole files (4), number of files whose header is enough (4), md5 of each
//                          name (16): first the whole ones and then the others, each group sorted
//   originals/<package>.hed, .len (size of the .pkg, 8 bytes) and <package>/<md5>.bin
//   originals/<package>.small   md5 and header (16 + 16) of the files that are only replaced and have no HD assets
//   out/<first>.hed        the index the app built
//   out/<first>.pkg        what goes after the original .pkg
//   out/info.bin           "OKNXOUT1", hash of the original .hed (8), size of the original .pkg (8), of the rest (8), of the .hed (8)
//   module.txt             what the module did the last time
#include <switch/types.h>
#include <switch/result.h>
#include <switch/arm/tls.h>
#include <switch/kernel/svc.h>
#include <switch/sf/service.h>

#define HIDDEN __attribute__((visibility("hidden")))
#define WEAK __attribute__((weak, visibility("default")))
HIDDEN __attribute__((aligned(16))) u8 moduleObject[0x400];         // rtld's record of this module; MOD0 points at it

// ---------------------------------------------------------------- basics (no C library here)
void* memcpy(void* d, const void* s, size_t n) { u8* a = d; const u8* b = s; while (n--) *a++ = *b++; return d; }
void* memset(void* d, int c, size_t n) { u8* a = d; while (n--) *a++ = (u8)c; return d; }
static bool same(const char* a, const char* b) { while (*a && *a == *b) a++, b++; return *a == *b; }
static bool begins(const char* s, const char* b) { while (*b) if (*s++ != *b++) return false; return true; }

typedef struct { char s[320]; size_t n; } Line;
static void put(Line* l, const char* s) { while (*s && l->n < sizeof l->s - 1) l->s[l->n++] = *s++; }
static void hexa(Line* l, u64 v, int digits) { while (digits--) { char c[2] = {"0123456789abcdef"[(v >> (digits * 4)) & 15], 0}; put(l, c); } }
static void num(Line* l, s64 v) {
    char b[24]; int i = 23; b[i] = 0;
    u64 u = v < 0 ? -(u64)v : (u64)v;
    do b[--i] = '0' + u % 10; while (u /= 10);
    if (v < 0) b[--i] = '-';
    put(l, b + i);
}

static u32 lockWord;
static void lock(void) { while (__atomic_exchange_n(&lockWord, 1, __ATOMIC_ACQUIRE)) svcSleepThread(50000); }
static void unlock(void) { __atomic_store_n(&lockWord, 0, __ATOMIC_RELEASE); }

// ---------------------------------------------------------------- SD card, through kaiHEN
extern Result smInit(void) __asm__("_ZN2nn2sm10InitializeEv") WEAK;
extern void smFini(void) __asm__("_ZN2nn2sm8FinalizeEv") WEAK;
extern Result smGet(Handle*, const char*, size_t) __asm__("_ZN2nn2sm16GetServiceHandleEPNS_3svc6HandleEPKcm") WEAK;

static Service ro, sd, report;
static s64 reportSize;
static char where[0x301];

static Result tryCard(void) {
    if (!smInit || !smFini || !smGet) return MAKERESULT(Module_Libnx, LibnxError_NotFound);
    Handle h = INVALID_HANDLE;
    Result rc = smInit();
    if (R_FAILED(rc)) return rc;
    rc = smGet(&h, "ldr:ro", 6);
    smFini();
    if (R_FAILED(rc)) return rc;
    serviceCreate(&ro, h);
    const u64 pid = 0;
    // AttachProcess: binds the session to the game. It stays open while the game runs
    rc = serviceDispatchIn(&ro, 65019, pid, .in_send_pid = true, .in_num_handles = 1, .in_handles = {CUR_PROCESS_HANDLE});
    if (R_FAILED(rc)) return rc;
    Handle hen = INVALID_HANDLE, root = INVALID_HANDLE;
    rc = serviceDispatchIn(&ro, 65004, pid, .in_send_pid = true, .out_handle_attrs = {SfOutHandleAttr_HipcCopy}, .out_handles = &hen);     // GetHomebrewSession
    if (R_FAILED(rc)) return rc;
    Service s;
    serviceCreate(&s, hen);
    rc = serviceDispatch(&s, 16, .out_handle_attrs = {SfOutHandleAttr_HipcCopy}, .out_handles = &root);     // GetFilesystemRoot
    serviceClose(&s);
    if (R_FAILED(rc)) return rc;
    serviceCreate(&s, root);
    rc = serviceDispatch(&s, 18, .out_num_objects = 1, .out_objects = &sd);         // OpenSdCardFileSystem
    serviceClose(&s);
    return rc;
}
static bool card;
// It can fail while the console is still busy starting the game, so it is tried several times. Waits up to `times` * 25 ms
static bool openCard(int times) {
    for (int i = 0; i < times && !card; i++) {
        if (i) svcSleepThread(25000000);
        memset(&ro, 0, sizeof ro); memset(&sd, 0, sizeof sd);
        card = R_SUCCEEDED(tryCard());
        if (!card) { serviceClose(&sd); serviceClose(&ro); }
    }
    return card;
}
// Raw requests: the C library's ones depend on data that a game's threads don't have. All with the lock taken, except reading
static void setPath(const char* a, const char* b, const char* c) {
    size_t n = 0;
    memset(where, 0, sizeof where);
    for (const char* p = a; *p && n < 0x300; p++) where[n++] = *p;
    for (const char* p = b; *p && n < 0x300; p++) where[n++] = *p;
    for (const char* p = c; *p && n < 0x300; p++) where[n++] = *p;
}
#define PATH .buffer_attrs = {SfBufferAttr_HipcPointer | SfBufferAttr_In}, .buffers = {{where, sizeof where}}
static Result sdMkdir(void) { return serviceDispatch(&sd, 2, PATH); }
static Result sdCreate(s64 size) { const struct { u32 option, pad; s64 size; } in = {0, 0, size}; return serviceDispatchIn(&sd, 0, in, PATH); }
static Result sdDelete(void) { return serviceDispatch(&sd, 1, PATH); }
static Result sdDeleteTree(void) { return serviceDispatch(&sd, 4, PATH); }
static Result sdOpen(u32 mode, Service* f) { return serviceDispatchIn(&sd, 8, mode, PATH, .out_num_objects = 1, .out_objects = f); }
static Result sdSize(Service* f, s64* n) { return serviceDispatchOut(f, 4, *n); }
static Result sdRead(Service* f, s64 off, void* b, u64 n, u64* got) {
    const struct { u32 option, pad; s64 offset; u64 size; } in = {0, 0, off, n};
    return serviceDispatchInOut(f, 0, in, *got, .buffer_attrs = {SfBufferAttr_HipcMapAlias | SfBufferAttr_Out | SfBufferAttr_HipcMapTransferAllowsNonSecure}, .buffers = {{b, n}});
}
static Result sdWrite(Service* f, s64 off, const void* b, u64 n, bool flush) {
    const struct { u32 option, pad; s64 offset; u64 size; } in = {flush, 0, off, n};
    return serviceDispatchIn(f, 1, in, .buffer_attrs = {SfBufferAttr_HipcMapAlias | SfBufferAttr_In | SfBufferAttr_HipcMapTransferAllowsNonSecure}, .buffers = {{b, n}});
}

static void say(Line* l) {          // to module.txt, with the lock taken
    if (l->n > sizeof l->s - 2) l->n = sizeof l->s - 2;
    l->s[l->n++] = '\n';
    if (report.session && R_SUCCEEDED(sdWrite(&report, reportSize, l->s, l->n, true))) reportSize += l->n;
    l->n = 0;
}

// ---------------------------------------------------------------- the game's modules, as rtld loaded them
typedef struct { s64 tag; u64 val; } Dyn;
typedef struct { u32 name; u8 info, other; u16 shndx; u64 value, size; } Sym;
typedef struct { u64 offset, info; s64 addend; } Rela;
typedef struct { uintptr_t base, end; const Sym* sym; u64 syms; const char* str; u64 strs; const Rela* rel[2]; u64 rels[2]; } Mod;

static bool in(const Mod* m, uintptr_t a, u64 n) { return a >= m->base && a <= m->end && n <= m->end - a; }
static bool code(u32 type) { return (type & 0xff) == MemType_CodeStatic || (type & 0xff) == MemType_CodeMutable; }

static bool readModule(uintptr_t base, Mod* m) {
    memset(m, 0, sizeof *m);
    m->base = m->end = base;
    for (int i = 0; i < 8; i++) {
        MemoryInfo mi; u32 page;
        if (R_FAILED(svcQueryMemory(&mi, &page, m->end)) || mi.addr != m->end || !code(mi.type) || (i && (mi.perm & Perm_X))) break;
        m->end = mi.addr + mi.size;
    }
    if (!in(m, base, 8)) return false;
    const uintptr_t mod0 = base + *(const u32*)(base + 4);
    if (!in(m, mod0, 8) || (mod0 & 3) || *(const u32*)mod0 != 0x30444f4d) return false;
    const uintptr_t dyn = mod0 + *(const s32*)(mod0 + 4);
    u64 v[64] = {0};
    for (int i = 0;; i++) {
        const Dyn* d = (const Dyn*)(dyn + i * sizeof(Dyn));
        if (i == 256 || !in(m, (uintptr_t)d, sizeof *d)) return false;
        if (!d->tag) break;
        if (d->tag > 0 && d->tag < 64) v[d->tag] = d->val;
    }
    // 5 STRTAB, 6 SYMTAB, 10 STRSZ, 4 HASH, 7/8 RELA, 23/2 JMPREL
    m->str = (const char*)(base + v[5]); m->strs = v[10];
    m->sym = (const Sym*)(base + v[6]);
    if (!v[5] || !v[6] || !in(m, base + v[5], v[10])) return false;
    if (v[4] && in(m, base + v[4], 8)) m->syms = ((const u32*)(base + v[4]))[1];
    else if (v[5] > v[6]) m->syms = (v[5] - v[6]) / sizeof(Sym);
    if (!m->syms || !in(m, base + v[6], m->syms * sizeof(Sym))) return false;
    if (v[7] && in(m, base + v[7], v[8])) { m->rel[0] = (const Rela*)(base + v[7]); m->rels[0] = v[8] / sizeof(Rela); }
    if (v[23] && in(m, base + v[23], v[2])) { m->rel[1] = (const Rela*)(base + v[23]); m->rels[1] = v[2] / sizeof(Rela); }
    return true;
}
static const char* nameOf(const Mod* m, u64 i) {
    if (i >= m->syms || m->sym[i].name >= m->strs) return "";
    const char* s = m->str + m->sym[i].name;
    for (const char* p = s; p < m->str + m->strs; p++) if (!*p) return s;
    return "";
}

// ---------------------------------------------------------------- nn::fs
typedef u64 FileHandle;
typedef u32 Rc;
static Rc (*rOpen)(FileHandle*, const char*, int);
static void (*rClose)(FileHandle);
static Rc (*rSize)(s64*, FileHandle);
static Rc (*rRead)(FileHandle, s64, void*, u64);
static Rc (*rReadO)(FileHandle, s64, void*, u64, const void*);
static Rc (*rReadN)(u64*, FileHandle, s64, void*, u64);
static Rc (*rReadNO)(u64*, FileHandle, s64, void*, u64, const void*);

static Rc romRead(FileHandle h, s64 off, void* b, u64 n) {
    if (rRead) return rRead(h, off, b, n);
    u64 got = 0;
    const Rc rc = rReadN(&got, h, off, b, n);
    return rc ? rc : got == n ? 0 : 0x202;
}

// Files the game is reading from the card. `h` is the real handle, or the record's own address if the game doesn't have that file
typedef struct { FileHandle h; bool fake; s64 base, size; Service f; } Served;
static Served served[48];
static const char Mods[] = "/kaihen/contents/0400b08022a58000/romfs/";

static const struct { u8 program; const char* id; const char* prefix; u8 packages; } Games[] = {{1, "kh1", "kh1_", 5}, {3, "kh2", "kh2_", 6}, {4, "bbs", "bbs_", 4}};
static const char* const Parts[] = {"first", "second", "third", "fourth", "fifth", "sixth"};
static int game = -1;
static char data[64];           // /switch/openkh-nx2/games/<id>/
static bool prepared, built;    // built: the app's package is valid for this game
static s64 builtBase;

enum { MaxNeed = 16384 };
static struct { char magic[8]; u32 count, light; u8 name[MaxNeed][16]; } need;
static u8 found[MaxNeed];
static u8 chunk[0x40000] __attribute__((aligned(4096)));

static u64 fnv(u64 h, const u8* p, u64 n) { while (n--) h = (h ^ *p++) * 0x100000001b3; return h; }

static bool readSmall(const char* name, void* out, u64 max, u64* got) {
    Service f;
    setPath(data, name, "");
    if (R_FAILED(sdOpen(1, &f))) return false;
    s64 n = 0;
    bool ok = R_SUCCEEDED(sdSize(&f, &n)) && n > 0 && (u64)n <= max && R_SUCCEEDED(sdRead(&f, 0, out, n, got)) && *got == (u64)n;
    serviceClose(&f);
    return ok;
}

// Copies a piece of a game file to the path in `where`
static Rc copyOut(FileHandle h, s64 off, s64 size) {
    Service f;
    Result rc = sdCreate(size);
    if (R_FAILED(rc)) { sdDelete(); rc = sdCreate(size); }      // there was one left half done
    if (R_FAILED(rc)) return rc;
    if (R_FAILED(rc = sdOpen(2, &f))) return rc;
    for (s64 at = 0; at < size && R_SUCCEEDED(rc); at += sizeof chunk) {
        const u64 n = size - at < (s64)sizeof chunk ? (u64)(size - at) : sizeof chunk;
        rc = romRead(h, off + at, chunk, n);
        if (R_SUCCEEDED(rc)) rc = sdWrite(&f, at, chunk, n, at + (s64)n >= size);
    }
    serviceClose(&f);
    if (R_FAILED(rc)) sdDelete();
    return rc;
}

// Opens a file of the app's build. It has to be there, so it is tried again if the card fails
static Result openBuilt(const char* name, Service* f, s64* size) {
    Result rc = 1;
    for (int i = 0; i < 10 && rc; i++) {
        if (i) svcSleepThread(20000000);
        setPath(data, "out/", name);
        if (R_SUCCEEDED(rc = sdOpen(1, f)) && R_FAILED(rc = sdSize(f, size))) serviceClose(f);
    }
    return rc;
}

// The same to data + name, with another name until it is complete, so that a cut doesn't leave a bad one
static Rc copyTo(FileHandle h, s64 off, s64 size, const char* name) {
    static char from[0x301];
    setPath(data, "originals/copy.tmp", "");
    Rc rc = copyOut(h, off, size);
    if (rc) return rc;
    memcpy(from, where, sizeof from);
    setPath(data, name, "");
    sdDelete();
    return serviceDispatch(&sd, 5, .buffer_attrs = {SfBufferAttr_HipcPointer | SfBufferAttr_In, SfBufferAttr_HipcPointer | SfBufferAttr_In}, .buffers = {{from, sizeof from}, {where, sizeof where}});
}

static int wanted(const u8* md5, int a, int b) {      // place in the request between a and b, or -1
    while (a <= b) {
        const int m = (a + b) / 2;
        int c = 0;
        for (int i = 0; i < 16 && !c; i++) c = (int)md5[i] - (int)need.name[m][i];
        if (!c) return m;
        if (c < 0) b = m - 1; else a = m + 1;
    }
    return -1;
}

static void fail(const char* what, Rc rc) { Line l = {.n = 0}; put(&l, "error "); put(&l, what); put(&l, " 0x"); hexa(&l, rc, 8); say(&l); }

// Adds headers to originals/<package>.small
static Rc addSmall(const char* name, size_t d, const u8* b, u64 n) {
    static char p[80];
    Service f;
    s64 size = 0;
    memcpy(p, name, d); memcpy(p + d, ".small", 7);
    setPath(data, p, "");
    Result rc = sdOpen(2 | 4, &f);
    if (R_FAILED(rc) && (R_FAILED(rc = sdCreate(0)) || R_FAILED(rc = sdOpen(2 | 4, &f)))) return rc;
    rc = sdSize(&f, &size);
    if (R_SUCCEEDED(rc)) rc = sdWrite(&f, size & ~31, b, n, true);
    serviceClose(&f);
    return rc;
}

// Before the game reads its first index: leaves on the card what the app asked for, and checks what it built
static void prepare(void) {
    char p[64], name[80];
    Line l = {.n = 0};
    u64 got = 0, copied = 0, bytes = 0, headers = 0;
    bool ok = true, firstRead = false;
    memset(&need, 0, 16);
    if (readSmall("need.bin", &need, sizeof need, &got) && *(const u64*)need.magic == 0x4445454e584e4b4f && need.count <= MaxNeed && need.light <= MaxNeed - need.count && got == 16 + (u64)(need.count + need.light) * 16) {
        put(&l, "asked for "); num(&l, need.count); put(&l, " whole, "); num(&l, need.light); put(&l, " headers"); say(&l);
    } else need.count = need.light = 0;
    setPath(data, "originals", ""); sdMkdir();
    u64 firstHash = 0; s64 firstPkg = 0;
    for (u32 k = 0; k < Games[game].packages && ok; k++) {
        FileHandle hed, pkg;
        l.n = 0; put(&l, "rom:/"); put(&l, Games[game].prefix); put(&l, Parts[k]); const size_t e = l.n; put(&l, ".hed"); l.s[l.n] = 0;
        memcpy(p, l.s, l.n + 1); l.n = 0;
        Rc rc = rOpen(&hed, p, 1);
        if (rc) { fail(p, rc); ok = false; break; }
        memcpy(p + e, ".pkg", 5);
        if ((rc = rOpen(&pkg, p, 1))) { rClose(hed); fail(p, rc); ok = false; break; }
        s64 size = 0, total = 0;
        rSize(&size, hed); rSize(&total, pkg);
        p[e] = 0;                                   // "rom:/kh2_first"
        const char* label = p + 5;
        // Is the copy of the index the one of this version of the game?
        u64 now = 0xcbf29ce484222325, old = now;
        for (s64 at = 0; at < size && !rc; at += sizeof chunk) {
            const u64 n = size - at < (s64)sizeof chunk ? (u64)(size - at) : sizeof chunk;
            if (!(rc = romRead(hed, at, chunk, n))) now = fnv(now, chunk, n);
        }
        if (!k) { firstHash = now; firstPkg = total; firstRead = !rc; }
        Service f;
        s64 have = -1, len = 0;
        setPath(data, "originals/", label);
        l.n = 0; put(&l, "originals/"); put(&l, label); const size_t d = l.n; put(&l, ".hed"); l.s[l.n] = 0; memcpy(name, l.s, l.n + 1); l.n = 0;
        setPath(data, name, "");
        if (R_SUCCEEDED(sdOpen(1, &f))) {
            sdSize(&f, &have);
            for (s64 at = 0; at < have && have == size; at += sizeof chunk) {
                const u64 n = size - at < (s64)sizeof chunk ? (u64)(size - at) : sizeof chunk;
                if (R_FAILED(sdRead(&f, at, chunk, n, &got)) || got != n) { have = -1; break; }
                old = fnv(old, chunk, n);
            }
            serviceClose(&f);
        }
        memcpy(name + d, ".len", 5);
        const bool known = have == size && old == now && readSmall(name, &len, 8, &got) && len == total;
        if (!rc && !known) {
            name[d] = 0; setPath(data, name, ""); sdDeleteTree(); sdMkdir();        // the pieces were from another version
            memcpy(name + d, ".hed", 5); setPath(data, name, ""); sdDelete();
            memcpy(name + d, ".small", 7); setPath(data, name, ""); sdDelete();
            memcpy(name + d, ".len", 5); setPath(data, name, ""); sdDelete();
            rc = sdCreate(8);
            if (R_SUCCEEDED(rc) && R_SUCCEEDED(rc = sdOpen(2, &f))) { rc = sdWrite(&f, 0, &total, 8, true); serviceClose(&f); }
            memcpy(name + d, ".hed", 5);
            if (!rc) rc = copyTo(hed, 0, size, name);       // last: without it the rest isn't used
            put(&l, "index of "); put(&l, label); say(&l);
        }
        name[d] = 0; setPath(data, name, ""); sdMkdir();        // the app deletes it with the pieces
        // The pieces. The first package that has a file is the one the game uses
        static u8 entries[0x2000] __attribute__((aligned(16)));
        static u8 small[0x4000];
        u32 smalls = 0;
        for (s64 at = 0; at < size && !rc && need.count + need.light; at += sizeof entries) {
            const u64 n = size - at < (s64)sizeof entries ? (u64)(size - at) : sizeof entries;
            if ((rc = romRead(hed, at, entries, n))) break;
            for (u64 i = 0; i + 32 <= n && !rc; i += 32) {
                int m = wanted(entries + i, 0, (int)need.count - 1);
                if (m < 0) m = wanted(entries + i, (int)need.count, (int)(need.count + need.light) - 1);
                if (m < 0 || found[m]) continue;
                found[m] = 1;
                const s64 off = *(const s64*)(entries + i + 16);
                const s32 length = *(const s32*)(entries + i + 24);
                if (length <= 0 || off < 0 || off + length > total) continue;
                if ((u32)m >= need.count && length >= 16) {
                    u8* q = small + smalls;
                    if ((rc = romRead(pkg, off, q + 16, 16))) break;
                    if (!*(const u32*)(q + 20)) {           // no HD assets
                        memcpy(q, entries + i, 16);
                        smalls += 32; headers++;
                        if (smalls == sizeof small) { rc = addSmall(name, d, small, smalls); smalls = 0; }
                        continue;
                    }
                }
                Line t = {.n = 0};
                put(&t, name); t.n = d; put(&t, "/");
                for (int b = 0; b < 16; b++) hexa(&t, entries[i + b], 2);
                put(&t, ".bin"); t.s[t.n] = 0;
                setPath(data, t.s, "");
                s64 there = -1;
                if (R_SUCCEEDED(sdOpen(1, &f))) { sdSize(&f, &there); serviceClose(&f); }
                if (there == length) continue;
                rc = copyTo(pkg, off, length, t.s);
                if (!rc) { copied++; bytes += length; }
            }
        }
        if (!rc && smalls) rc = addSmall(name, d, small, smalls);
        if (rc) { fail(label, rc); ok = false; }
        rClose(hed); rClose(pkg);
    }
    if (need.count + need.light) {
        put(&l, "copied "); num(&l, headers); put(&l, " headers and "); num(&l, copied); put(&l, " files, "); num(&l, bytes); put(&l, " bytes"); put(&l, ok ? "" : ", not finished"); say(&l);
        if (ok) { setPath(data, "need.bin", ""); sdDelete(); }          // done
    }
    struct { u64 magic, hash; s64 base, rest, hed; } info;
    bool there = false;
    for (int i = 0; i < 3 && !there; i++) { if (i) svcSleepThread(20000000); there = readSmall("out/info.bin", &info, sizeof info, &got) && got == sizeof info && info.magic == 0x3154554f584e4b4f; }
    if (there && !firstRead) { put(&l, "error the game's index couldn't be read"); say(&l); }
    else if (there) {
        built = info.hash == firstHash && info.base == firstPkg;
        builtBase = info.base;
        if (!built) { put(&l, "the game was updated: apply the mods again"); say(&l); }
        // Both files or none: the index alone would send the game to places that don't exist
        for (int i = 0; i < 2 && built; i++) {
            Service f; s64 size = 0;
            put(&l, Games[game].prefix); put(&l, i ? "first.pkg" : "first.hed"); l.s[l.n] = 0; memcpy(p, l.s, l.n + 1); l.n = 0;
            const Result r = openBuilt(p, &f, &size);
            if (R_SUCCEEDED(r)) serviceClose(&f);
            if (R_FAILED(r) || size != (i ? info.rest : info.hed)) { built = false; fail(p, r); put(&l, "mods off: apply them again"); say(&l); }
        }
        if (built) { put(&l, "mods on"); say(&l); }
    }
}

static Served* of(FileHandle h) {
    if (h) for (u32 i = 0; i < sizeof served / sizeof *served; i++) if (served[i].h == h) return &served[i];
    return 0;
}

// Looks for the file on the card. With the lock taken
static void serve(FileHandle* h, const char* path, Rc* rc) {
    const char* rel = path + 5;
    if (!*rel || begins(rel, "../")) return;
    Served* s = 0;
    for (u32 i = 0; i < sizeof served / sizeof *served && !s; i++) if (!served[i].h) s = &served[i];
    if (!s) return;
    Line first = {.n = 0};
    put(&first, Games[game].prefix); put(&first, "first.hed"); first.s[first.n] = 0;
    Service f;
    Result r = 1;
    s64 size = 0;
    bool rest = false;
    if (built && !*rc) {
        const bool hed = same(rel, first.s);
        memcpy(first.s + first.n - 4, ".pkg", 5);
        if (hed || same(rel, first.s)) { r = openBuilt(rel, &f, &size); rest = !hed; if (r) fail(rel, r); }
    }
    if (r) { setPath(Mods, rel, ""); for (char* c = where; *c; c++) if (*c == '\\') *c = '/'; r = sdOpen(1, &f); }
    if (R_FAILED(r)) return;
    if (R_FAILED(sdSize(&f, &size))) { serviceClose(&f); return; }
    s->f = f; s->base = rest ? builtBase : 0; s->size = s->base + size; s->fake = *rc != 0;
    if (s->fake) { *h = (FileHandle)s; *rc = 0; }
    __atomic_store_n(&s->h, *h, __ATOMIC_RELEASE);
    Line l = {.n = 0};
    put(&l, "from the card: "); put(&l, rel); say(&l);
}

static void startReport(void) {
    setPath(data, "module.txt", "");
    sdDelete();
    if (R_FAILED(sdCreate(0)) || R_FAILED(sdOpen(2 | 4, &report))) report.session = 0;
    reportSize = 0;
    Line l = {.n = 0};
    put(&l, "OpenKH-NX module 3"); say(&l);
}

static Rc hOpen(FileHandle* h, const char* path, int mode) {
    if (mode != 1 || !begins(path, "rom:/")) return rOpen(h, path, mode);
    lock();
    if (!card && !prepared && begins(path + 5, Games[game].prefix)) {      // last chance: from here on the game would use its own files
        if (openCard(80)) { startReport(); Line l = {.n = 0}; put(&l, "the card took a while to open"); say(&l); }
        else prepared = true;
    }
    if (!card) { unlock(); return rOpen(h, path, mode); }
    if (!prepared && begins(path + 5, Games[game].prefix)) { prepared = true; prepare(); }
    Rc rc = rOpen(h, path, mode);
    serve(h, path, &rc);
    unlock();
    return rc;
}
static void hClose(FileHandle h) {
    lock();
    Served* s = of(h);
    const bool fake = s && s->fake;
    if (s) { serviceClose(&s->f); __atomic_store_n(&s->h, 0, __ATOMIC_RELEASE); }
    unlock();
    if (!fake) rClose(h);
}
static Rc hSize(s64* o, FileHandle h) {
    const Served* s = of(h);
    if (!s) return rSize(o, h);
    *o = s->size;
    return 0;
}
// Up to `base` it is the game's own file, and from there on the card's
static Rc get(Served* s, u64* got, s64 off, u8* b, u64 n) {
    if (off < 0) return 0x202;
    if (off >= s->size) n = 0; else if (n > (u64)(s->size - off)) n = s->size - off;
    *got = n;
    if (off < s->base) {
        const u64 k = n < (u64)(s->base - off) ? n : (u64)(s->base - off);
        const Rc rc = romRead(s->h, off, b, k);
        if (rc) return rc;
        off += k; b += k; n -= k;
    }
    while (n) {
        u64 k = 0;
        Result rc = 1;
        for (int i = 0; i < 3 && rc; i++) rc = sdRead(&s->f, off - s->base, b, n, &k);
        if (R_FAILED(rc)) return rc;
        if (!k || k > n) return 0x202;
        off += k; b += k; n -= k;
    }
    return 0;
}
static Rc all(Served* s, s64 off, void* b, u64 n) { u64 got; const Rc rc = get(s, &got, off, b, n); return rc ? rc : got == n ? 0 : 0x177a02; }     // out of range
static Rc hRead(FileHandle h, s64 o, void* b, u64 n) { Served* s = of(h); return s ? all(s, o, b, n) : rRead(h, o, b, n); }
static Rc hReadO(FileHandle h, s64 o, void* b, u64 n, const void* x) { Served* s = of(h); return s ? all(s, o, b, n) : rReadO(h, o, b, n, x); }
static Rc hReadN(u64* g, FileHandle h, s64 o, void* b, u64 n) { Served* s = of(h); return s ? get(s, g, o, b, n) : rReadN(g, h, o, b, n); }
static Rc hReadNO(u64* g, FileHandle h, s64 o, void* b, u64 n, const void* x) { Served* s = of(h); return s ? get(s, g, o, b, n) : rReadNO(g, h, o, b, n, x); }

static struct { const char* name; void** real; void* mine; } hooks[] = {
    {"_ZN2nn2fs8OpenFileEPNS0_10FileHandleEPKci", (void**)&rOpen, hOpen},
    {"_ZN2nn2fs9CloseFileENS0_10FileHandleE", (void**)&rClose, hClose},
    {"_ZN2nn2fs11GetFileSizeEPlNS0_10FileHandleE", (void**)&rSize, hSize},
    {"_ZN2nn2fs8ReadFileENS0_10FileHandleElPvm", (void**)&rRead, hRead},
    {"_ZN2nn2fs8ReadFileENS0_10FileHandleElPvmRKNS0_10ReadOptionE", (void**)&rReadO, hReadO},
    {"_ZN2nn2fs8ReadFileEPmNS0_10FileHandleElPvm", (void**)&rReadN, hReadN},
    {"_ZN2nn2fs8ReadFileEPmNS0_10FileHandleElPvmRKNS0_10ReadOptionE", (void**)&rReadNO, hReadNO},
};
enum { Hooks = sizeof hooks / sizeof *hooks, MaxMods = 20 };
static Mod mods[MaxMods];

// Puts the watchers in place; if anything essential is missing, the game is left as it was
static void install(void) {
    Line l = {.n = 0};
    u32 n = 0;
    for (uintptr_t at = 0; n < MaxMods;) {
        MemoryInfo mi; u32 page;
        if (R_FAILED(svcQueryMemory(&mi, &page, at))) break;
        if (code(mi.type) && (mi.perm & Perm_X) && readModule(mi.addr, &mods[n])) {
            if ((uintptr_t)moduleObject < mods[n].base || (uintptr_t)moduleObject >= mods[n].end) n++;
        }
        if (mi.addr + mi.size <= at) break;
        at = mi.addr + mi.size;
    }
    for (u32 m = 0; m < n; m++) for (u64 i = 1; i < mods[m].syms; i++) {
        const Sym* s = &mods[m].sym[i];
        if (!s->shndx || !s->value || !in(&mods[m], mods[m].base + s->value, 4)) continue;
        const char* name = nameOf(&mods[m], i);
        if (name[0] != '_') continue;
        for (u32 k = 0; k < Hooks; k++) if (!*hooks[k].real && same(name, hooks[k].name)) *hooks[k].real = (void*)(mods[m].base + s->value);
    }
    if (!rOpen || !rClose || !rSize || !(rRead || rReadN)) {
        put(&l, "nn::fs not found:");
        for (u32 k = 0; k < Hooks; k++) if (!*hooks[k].real) { put(&l, " "); num(&l, k); }
        say(&l);
        return;
    }
    u32 done[Hooks] = {0}, left = 0;
    for (u32 m = 0; m < n; m++) for (int t = 0; t < 2; t++) for (u64 i = 0; i < mods[m].rels[t]; i++) {
        const Rela* r = &mods[m].rel[t][i];
        const u32 type = (u32)r->info;
        if (type != 1026 && type != 1025 && type != 257) continue;      // JUMP_SLOT, GLOB_DAT, ABS64
        const char* name = nameOf(&mods[m], r->info >> 32);
        if (name[0] != '_') continue;
        for (u32 k = 0; k < Hooks; k++) if (*hooks[k].real && same(name, hooks[k].name)) {
            const uintptr_t slot = mods[m].base + r->offset;
            MemoryInfo mi; u32 page;
            if ((slot & 7) || !in(&mods[m], slot, 8) || R_FAILED(svcQueryMemory(&mi, &page, slot)) || (mi.perm & Perm_Rw) != Perm_Rw) { left++; continue; }
            __atomic_store_n((void**)slot, hooks[k].mine, __ATOMIC_RELEASE);
            done[k]++;
        }
    }
    put(&l, "links:");
    for (u32 k = 0; k < Hooks; k++) { put(&l, " "); num(&l, done[k]); }
    put(&l, " read-only: "); num(&l, left);
    say(&l);
}

HIDDEN void moduleInit(void) {          // rtld runs it before the game
    u64 program = 0;
    if (R_FAILED(svcGetInfo(&program, InfoType_ProgramId, CUR_PROCESS_HANDLE, 0)) || program >> 12 != 0x0400b08022a58) return;
    for (u32 i = 0; i < sizeof Games / sizeof *Games; i++) if (Games[i].program == (program & 0xfff)) game = i;
    if (game < 0) return;       // the collection's menu and the other programs aren't touched
    Line p = {.n = 0};
    put(&p, "/switch/openkh-nx2/games/"); put(&p, Games[game].id); put(&p, "/"); p.s[p.n] = 0;
    memcpy(data, p.s, p.n + 1);
    if (openCard(8)) startReport();
    install();          // even without the card: it is tried again when the game opens its first file
}
