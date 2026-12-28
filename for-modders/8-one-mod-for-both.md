# 8. One mod for Switch 1 and Switch 2

How to pack a mod so that the same repository works in OpenKH-NX (Switch 1, Atmosphère) and OpenKH-NX2 (Switch 2, kaiHEN).

> On a real Switch 2, only one hook in Birth by Sleep has been tested, and it works. The rest of what is said here about Switch 2 comes from tests on a PC and from
> kaiHEN's documentation.

## What each console takes

| In your mod | Switch 1 | Switch 2 |
|---|---|---|
| Files in `mod.yml` (`assets`) | Yes | **Yes, the same ones** |
| `.kh1pcpatch`, `.kh2pcpatch`, `.bbspcpatch`, package folders (`kh2_first/original/...`) | Yes | **Yes, the same ones** |
| `.lub` scripts of the game itself (BBS) | Yes, they are game files | **Yes, the same ones** |
| Loose files (videos, settings) | `atmosphere/.../romfs` | The same ones, in `kaihen/.../romfs` |
| `.lua` scripts for LuaBackend | **No**: skipped with a warning | **No**: skipped with a warning |
| `.dll` | **No** | **No** |
| `.ips` | Yes | **Don't use them**, see below |
| `subsdk` module | Yes | Yes, but it has to be another build |

- **A mod with files only already works on both.** You don't have to do anything.
- **A `.lua` never runs, on either console.** What it does has to be written in C: [2. Lua scripts](2-lua-scripts.md).
- **A Switch 1 `.ips` never works on Switch 2**: the executable is another one, with other addresses. kaiHEN can apply a new one, but not if the game's executable is
  compressed in a certain way (ZBIC), and we don't know if these are. A module can change the code by itself there, so you don't need it.

## Folders

```
mod.yml                                     both consoles
icon.png
assets/...                                  both consoles
atmosphere/                                 only Switch 1
  contents/010090C022978004/exefs/subsdk4
  contents/010090C022978004/romfs/mymod/config.txt
  exefs_patches/My mod/F6716B59006BE88B0C55874FBF83DC3B24AB4D93.ips
kaihen/                                     only Switch 2
  contents/0400b08022a58000/exefs/subsdk4
  contents/0400b08022a58000/romfs/mymod/config.txt
```

| Game | Folder on Switch 1 | Folder on Switch 2 |
|---|---|---|
| Kingdom Hearts | `010090C022978001` | `0400b08022a58000` |
| Kingdom Hearts II | `010090C022978003` | `0400b08022a58000` |
| Birth by Sleep | `010090C022978004` | `0400b08022a58000` |

Each app installs `assets` and its own folder, and ignores the other one.

- **On Switch 2 the three games share the folder.** Give your files a folder of their own, and check the game in your module.
- **If your mod has a `kaihen` folder, the `romfs` files in `atmosphere` aren't used on Switch 2.** Copy them there too.
  If it doesn't have one, OpenKH-NX2 takes the loose files in `atmosphere/.../romfs`, so a mod with only videos needs nothing else.
- **If your mod has code for one console only**, the other app shows it but doesn't let you turn it on.
- Use a number from `subsdk2` to `subsdk8`. `subsdk9` belongs to OpenKH-NX2. Two mods with the same number can't go together.

## `mod.yml`

The same for both:

```yaml
title: My mod
originalAuthor: Your name
description: What it does.
game: bbs            # bbs, kh1 or kh2
assets:
  - name: arc/pc/p01init.arc
    method: copy
    source:
      - name: assets/arc/pc/p01init.arc
```

If the mod only has code, leave `assets` out.

## Code: one source, two builds

[`both/`](both) builds the same C file for the two consoles and makes the folders above, with the `.ips` that Switch 1 needs.

```c
#include "both.h"

#define PLAYER AT(0xAAAAAAA, 0xBBBBBBB)     // its address on Switch 1 and on Switch 2

static void (*original)(void*, float);

static void on_frame(void* a, float time) {
    original(a, time);
    char* player = PTR(mod_base + PLAYER);
    if (player && INT(player + 0x31C) == 16) FLOAT(player + 0x1A8) = 1.15f;
}

__attribute__((visibility("hidden"))) void moduleInit(void) {
    if (mod_start(4)) return;               // 1 KH1, 3 KH2, 4 BBS
    EVERY_FRAME(on_frame, &original);
}
```

1. Start from [`both/script.c`](both/script.c). Write your script only once.
2. For each variable, put the two addresses in `AT(switch 1, switch 2)`. [`addresses.html`](addresses.html) gives one from the other. The fields of the objects
   (`+0x31C`) are the same on both.
3. On Linux or WSL, with `clang-18` and `lld`:

   ```
   python3 both/build-both.py bbs script.c "My mod" --out MyModRepository
   ```

4. Copy the `.elf` files it leaves to a safe place. You need them to find out where a crash was. Don't publish them.

| In the code | What it does |
|---|---|
| `mod_start(4)` | Checks the game and its version. Call it first |
| `EVERY_FRAME(mine, &original)` | Runs `mine` every frame, like `_OnFrame` |
| `MOD_HOOK(0x120C0C, 0x1267BC, mine, &original)` | A hook at the start of any function: Switch 1 address, Switch 2 address |
| `AT(s1, s2)` | The address of the console it is being built for |

- With `MOD_HOOK`, add `--main` and the `exefs/main` of your own Switch 1 game: it needs to know which instruction is there.
- On Switch 1 **the module and the `.ips` have to come from the same build**. If they don't, the module does nothing.
- On Switch 1 the hooks use the free room at the end of the game's code. A mod that uses the same room, like Mirage Arena Reborn, can't go together with yours.
- This has been checked on a PC with the real executables of the three games on both consoles. Test yours on a console before publishing it.

## Publishing

1. Put everything in a public GitHub repository, with `mod.yml` at the root. If the main branch is the PC version, use a branch called `nswitch-mod`.
2. Add a `.gitattributes` with `* -text`, so that Git doesn't change the files.
3. Add the topic **`openkhnx-mod`**. The mod shows up in both apps.
4. In the README, say which consoles and which version of the game it has been tested on.

To give it out without GitHub, make a `.zip` of the same folder. It goes in `/switch/openkh-nx/install/` on Switch 1 and in `/switch/openkh-nx2/install/` on Switch 2.

Don't include game files (`main`, `sdk`, `.hed`, `.pkg`).

## Before publishing

- [ ] `assets` has the files for the game itself, and `kaihen` and `atmosphere` have the same `romfs` files.
- [ ] The module checks the game with `mod_start`.
- [ ] No `.lua` or `.dll` is needed for the mod to work.
- [ ] The README says what has been tested, and on which console.
