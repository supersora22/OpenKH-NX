# 3. DLLs and code

All of this has only been tested in **Birth by Sleep**.

## The two pieces

| Piece | What for | Where it goes |
|---|---|---|
| `.ips` patch | Changing instructions or values in the executable | `atmosphere/exefs_patches/<your mod>/<BUILD ID>.ips` |
| `subsdk` module | Adding new code, the equivalent of the DLL | `atmosphere/contents/<game ID>/exefs/subsdk2` |

For a small change the `.ips` is enough. A module also needs an `.ips` that makes the game call it.
**Both have to come from the same build.** If you mix them, the game crashes.

## What you need

- Your own `exefs` dump (`main` and `sdk`) of the version you have installed.
- Linux or WSL with `clang`, `lld`, `llvm`, and Python with `capstone`, `keystone-engine`, `lz4` and `unicorn`.
- The mod's source code. Without it you have to study the disassembled DLL, which is much more work.

The **build ID** is bytes `0x40` to `0x5F` of `main`. If it doesn't match the patch's, Atmosphère doesn't apply it.

## Making an `.ips`

In the patch, each position is the address in the executable **plus `0x100`** (the file's header).
Always check the original bytes before changing anything.

```python
import struct
from keystone import Ks, KS_ARCH_ARM64, KS_MODE_LITTLE_ENDIAN

BUILD = 'F6716B59006BE88B0C55874FBF83DC3B24AB4D93'
image = open('main.img', 'rb').read()       # the decompressed executable, as it is loaded
ks = Ks(KS_ARCH_ARM64, KS_MODE_LITTLE_ENDIAN)
asm = lambda text, where: bytes(ks.asm(text, where)[0])

# address, original instruction, new instruction
changes = [
    (0x106364, 'fmov s1, #2.0', 'fmov s1, #1.5'),
]

ips = b'PATCH'
for where, before, after in changes:
    a, d = asm(before, where), asm(after, where)
    assert image[where:where + len(a)] == a, 'no match at %X' % where
    assert len(a) == len(d)
    ips += struct.pack('>I', where + 0x100)[1:] + struct.pack('>H', len(d)) + d
open(BUILD + '.ips', 'wb').write(ips + b'EOF')
```

Limit of the format: 24-bit positions, that is, up to `0xFFFFFF`.

## Adding new code

### Hooking a function

On PC you write a jump in memory. Here you can't, so the `.ips` leaves the jump ready:

1. The game's function jumps to a piece of code added by the patch, in the **gap** left at the end of the code.
2. That piece reads a **slot**: 8 bytes of writable memory where the module leaves the address of its function.
3. If the slot is empty, it runs the original instruction and returns. That way the game works even if the module is missing.

If the instruction you remove depends on its position (`adrp`, `bl`, `b.eq`, `cbz`...), you can't copy it somewhere else without recalculating it.

In BBS:

| What | Address | Size |
|---|---|---|
| Gap for code | `4D1340` to `4D2000` | 3264 bytes |
| Free memory for slots | `D0E65A8` to `D0E7000` | 2648 bytes |

**Mirage Arena Reborn and BBS KH2-Style use the same gap.** Two mods that change the same place can't be used together.
If you share yours, say which addresses it takes.

### Starting the module

The game exports `nnMain`, which tells you where it is loaded. Check that your patch is in place before touching anything.

```c
extern void nnMain(void);
#define NNMAIN  0x3B2AF0UL          /* its address in BBS */
#define MARK    0x4D1340UL          /* text your .ips leaves in the gap */
#define SLOT    0xD0E6600UL

static char *base;
static void my_hook(char *player);

__attribute__((visibility("default"))) void mod_init(void) {
    static const char mark[16] = "MY-MOD-1.0";
    base = (char *)&nnMain - NNMAIN;
    for (int i = 0; i < 16; i++)
        if (base[MARK + i] != mark[i]) return;      /* the patch is missing or it is another version */
    *(void (**)(char *))(base + SLOT) = my_hook;
}

static void my_hook(char *player) {
    if (!player) return;
    /* here, what the script or the DLL did */
}
```

Compiler options we use:

```
clang --target=aarch64-none-elf -mcpu=cortex-a57 -O2 -fPIC -ffreestanding -fno-builtin
      -fvisibility=hidden -fno-stack-protector -fno-asynchronous-unwind-tables
      -fno-strict-aliasing -fno-plt
```

It is linked with `ld.lld -shared -Bsymbolic -init=mod_init` and then converted to NSO.
If you have access to the Mirage Arena Reborn code (`nswitch-source` branch), there is a full example in `Tools/Switch`:
`Effects` (module), `module.ld` (linking), `ModuleFile.py` (conversion to NSO) and `BuildPatch.py` (patch).

## What replaces Windows

| PC | Switch |
|---|---|
| `VirtualProtect` + writing code | `.ips` patch |
| `CreateThread`, `Sleep`, mutexes | `nn::os` functions |
| Winsock | `nn::socket`, after requesting the network with `nn::nifm` |
| `fopen` for reading | `nn::fs` on `rom:/` |
| `fopen` for writing | `romfs` is read-only |
| Direct3D, ImGui | They don't exist: draw with the game's own functions |
| Keyboard | The console's keyboard |
| `__try` / `__except` | No protection: check the data beforehand |

You can only use functions exported by the `sdk` of your version of the game. Compare your undefined symbols (`llvm-nm -u`) with its exports before testing.
