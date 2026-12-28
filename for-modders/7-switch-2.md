# 7. Switch 2 (kaiHEN)

How to bring a mod with code from the Switch 1 version to the **native Switch 2 version**. File mods need no changes.

> **What has been tested.** On a real Switch 2: modules load, and they can open the SD card, read files and copy the executable.
> `nx2_start` and `nx2_hook` work there too: tested with one hook in Birth by Sleep. In KH1 and KH2, and for `nx2_write` and `nx2_gate`, only on a PC with the real executables.

## Addresses

The executables are different, but they come from the same code, in the same order. Almost every function has been paired:

| Game | Functions in Switch 1 | Paired |
|---|---|---|
| Birth by Sleep | 18,733 | 18,730 |
| Kingdom Hearts | 10,411 | 10,408 |
| Kingdom Hearts II | 20,284 | 20,281 |

- **[`addresses.html`](addresses.html)**: download it and open it in your browser. Paste addresses, or a whole script, and it gives the ones of the other version.
  It works in both directions, also for places inside a function.
- **[`addresses/`](addresses)**: the same tables as `.csv`, for Ghidra, IDA or your own tools. They have the start of each function and the variables the code uses.
- **[`switch-2/compare.py`](switch-2/compare.py)**: shows a function on both consoles, side by side. It needs the two `main` files from your own copy of the game.

Most variables just move by a fixed amount:

| Game | First variables | The rest |
|---|---|---|
| BBS | `+2E000` | `+D4E000`, from `CF942F0` on |
| KH1 | `+22000` | `+D42000`, from `24585B0` on |
| KH2 | `+2E000` | `+D4E000`, from `94A660` on |

All the addresses are relative to the start of `main`, and only for these versions of the game:

| Game | Switch 1 build ID | Switch 2 build ID |
|---|---|---|
| BBS | `F6716B59006BE88B0C55874FBF83DC3B24AB4D93` | `4F4A750DF8FEDCD974FEF360E2BE4B31337BE7A2` |
| KH1 | `BADF2FAF580B712464365C4D529D92C9D9511A9B` | `2C539D754F013CA27366B9AAA8AF65DFBD1AC7C2` |
| KH2 | `E1BCED80FFD14436980F7490B1D3C3E7EAF06E7A` | `D3A7E06C2BEFD73DE1D75E040CA0B7AB4BEA1B08` |

**These tables don't have PC addresses.** If you start from a PC mod, find the Switch 1 address first ([4. Finding addresses](4-finding-addresses.md)), and then convert it.

## What changes from Switch 1

| | Switch 1 (Atmosphère) | Switch 2 (kaiHEN) |
|---|---|---|
| Modules | `atmosphere/contents/<game ID>/exefs/` | `kaihen/contents/0400b08022a58000/exefs/` |
| Loose files | `atmosphere/contents/<game ID>/romfs/` | `kaihen/contents/0400b08022a58000/romfs/` |
| Who loads a module | Only that game | **The three games and the collection's menu** |
| Program IDs | `010090C022978001`, `…003`, `…004` | `0400B08022A58001`, `…003`, `…004` |
| Writing to the game's code | Not possible: `.ips` and slots | **Possible**, with a kaiHEN command |
| Fields of the objects | | The same in everything compared so far |
| Start of a function | `stp x29, x30…` or `sub sp…` | Usually `pacibsp` before that |
| End of a function | `ret` | Usually `retab` |

## Rules that crash the game if you forget them

1. **Check which game you are in first.** Your module is loaded in the other two games too. `nx2_start` does it.
2. **Build with `-ffixed-x18`.** On Switch 2 that register belongs to the console.
3. **Don't use `subsdk9`.** It is OpenKH-NX2's module. Any other number is fine.
4. **Don't end a function with a plain `ret` if it started with `pacibsp`.** The return address is signed: jump to the function's own end, or use `retab` with the
   stack as it was on entry.
5. **Return addresses read from the stack are signed.** Clean them with `xpaci` before comparing them. In a hook on the first instruction, `x30` isn't signed yet.
6. **Don't read files in the module's start function.** `rom:/` files are given by `subsdk9`, which may not have started yet. Do it on the first frame.
7. **If you import a function that doesn't exist, the game doesn't start.** Compare yours with the console's.

## Hooks

[`switch-2/nx2.h`](switch-2/nx2.h) sets hooks and changes code without an `.ips`. [`example.c`](switch-2/example.c) and [`build.sh`](switch-2/build.sh) make a small module.

```c
#include "nx2.h"

static int (*original)(void* player, int hit);
static int mine(void* player, int hit) { return original(player, hit / 2); }

__attribute__((visibility("hidden"))) void moduleInit(void) {
    if (nx2_start(4)) return;                                   // 1 KH1, 3 KH2, 4 BBS
    nx2_hook(0x1267BC, (void*)mine, (void**)&original);         // 120C0C on Switch 1
    static const uint32_t old = 0x71003d3f, now = 0x7100513f;   // cmp w9, #0xf -> cmp w9, #0x14
    nx2_write(0x2E7E1C, &old, &now, 4);
}
```

| Function | What it does |
|---|---|
| `nx2_start(game)` | Checks the game and its version, and opens the session with kaiHEN. Call it first |
| `nx2_hook(rva, mine, &original)` | At the start of a function, or on a `bl` to change only that call |
| `nx2_write(rva, old, now, bytes)` | Changes instructions, constants or data. If the old bytes don't match, it writes nothing (`0x35C`) |
| `nx2_gate(rva, mine)` | A fixed address inside `main` that leads to one of your functions |

- They return `0` if it went well. `0x1759` is kaiHEN saying that the place isn't code or constants: use the current `nx2.h`, which writes normal data directly.
- **Call them only from the module's start function**, before the game runs. Later on, another thread could be running what you change.
- They can't go on a conditional branch (`b.eq`, `cbz`, `tbz`): choose another instruction.
- In a hook in the middle of a function, keep every register except `x16` and `x17`.

Each hook takes 12 bytes at the end of the game's code, shared by all the mods:

| Game | Room | Hooks |
|---|---|---|
| BBS | `4E73C0` to `4E8000` | 261 |
| KH1 | `300DD0` to `301000` | 46 |
| KH2 | `419EB0` to `41A000` | 28 |

kaiHEN also takes `.ips` files, in `kaihen/exefs_patches/<your mod>/<BUILD ID>.ips`, but not for executables compressed with ZBIC. With `nx2_write` that doesn't matter.

## Scripts

Lua scripts don't run on Switch 2 either: rewrite what they do in C, as on Switch 1 ([2. Lua scripts](2-lua-scripts.md)).
[`switch-2/script.c`](switch-2/script.c) is a module ready to fill in. It does the job of `_OnFrame`.
If you want it for Switch 1 too, start from [`both/script.c`](both/script.c) instead ([8. One mod for both](8-one-mod-for-both.md)).

1. Get the Switch 1 address of each variable of the script, and convert it with [`addresses.html`](addresses.html).
2. Write what it did inside `on_frame`. The fields of the objects are the same as on Switch 1.
3. Build it: `bash switch-2/build.sh script.c subsdk4`.
4. Put `subsdk4` in `kaihen/contents/0400b08022a58000/exefs/` of your mod.

Where to run something every frame. In the three games it is the function that reads the controller:

| Game | `GAME` | `EVERY_FRAME` | On Switch 1 | |
|---|---|---|---|---|
| BBS | `4` | `0x13900` | `0x13360` | The Switch 1 one is used by a published mod |
| KH1 | `1` | `0x1985C0` | `0x190F70` | Found by what it does. Nobody has tried it yet |
| KH2 | `3` | `0x3193B0` | `0x3087F8` | Found by what it does. Nobody has tried it yet |

It may not run during loads or videos, or it may run more than once in a frame. Don't use it to count time.

If the script changes the game's code (it writes instructions, not values), use `nx2_write` in `moduleInit` instead.

A module works for one game. For scripts of two games, make two modules with different numbers, or one that checks both.

## Publishing

See [8. One mod for Switch 1 and Switch 2](8-one-mod-for-both.md): what each console takes, the folders, and how to build both versions from one source.
