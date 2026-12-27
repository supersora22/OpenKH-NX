# Porting mods and scripts from PC to Switch

A guide to bringing **KINGDOM HEARTS HD 1.5+2.5 ReMIX** mods from PC (OpenKH, patches, Lua scripts, DLLs) to the native Nintendo Switch 1 version.

On Switch 2 (kaiHEN) file mods are the same. Code has to be built again with other addresses: see [7. Switch 2](7-switch-2.md).
To pack one mod for both consoles: [8. One mod for Switch 1 and Switch 2](8-one-mod-for-both.md). To convert addresses between the two consoles, use [`addresses.html`](addresses.html).

It comes from real ports: Mirage Arena Reborn, BBS KH2-Style, Improved Camera and the KH1 and KH2 Spanish Mix.

## Where to start

Look at what the mod contains. If it mixes several things, port each part separately.

| The mod contains | Possible? | Guide |
|---|---|---|
| Textures, voices, music, texts, models | Almost always, often without changing anything | [1. File mods](1-file-mods.md) |
| `.kh1pcpatch`, `.kh2pcpatch`, `.bbspcpatch` | Same as above | [1. File mods](1-file-mods.md) |
| LuaBackend `.lua` scripts | Yes, but they have to be rewritten | [2. Lua scripts](2-lua-scripts.md) |
| A `.dll` | Yes, with its source code. Without it, very hard | [3. DLLs and code](3-dlls-and-code.md) |
| A PC memory address | You have to find the equivalent one | [4. Finding addresses](4-finding-addresses.md) |

Then: [5. Testing and publishing](5-testing-and-publishing.md), [6. Known errors](6-known-errors.md), [7. Switch 2](7-switch-2.md) and
[8. One mod for Switch 1 and Switch 2](8-one-mod-for-both.md).

For new Birth by Sleep `.arc` files there is also a tool, [`texture-table.html`](texture-table.html): download it and open it in your browser.

## What changes between PC and Switch

| | PC | Switch |
|---|---|---|
| Packages | `.hed` + `.pkg` | The same, with the same format and encryption |
| Internal file names | — | Almost all the same |
| Processor | x86-64 | ARM64: no PC code works |
| Memory addresses | Those of the `.exe` | Different ones |
| External Lua scripts | LuaBackend | Doesn't exist |
| DLL loader | Panacea | Atmosphère's `subsdk` modules and `.ips` patches |
| Game code in memory | Can be written to | Read-only |

## Programs in the collection

| Game | ID | Packages |
|---|---|---|
| Kingdom Hearts | `010090C022978001` | `kh1_first` to `kh1_fifth` |
| Kingdom Hearts II | `010090C022978003` | `kh2_first` to `kh2_sixth` |
| Birth by Sleep | `010090C022978004` | `bbs_first` to `bbs_fourth` |

The game looks in the `_first` package first. That is why OpenKH-NX only rebuilds that one.

## What has been tested

- **Files:** KH1, KH2 and BBS.
- **Code (modules and patches):** only **BBS**, with the executable whose build ID is `F6716B59006BE88B0C55874FBF83DC3B24AB4D93`.
  The method should be the same in KH1 and KH2, but the addresses are different and nobody has tried it here.

## Before publishing

- Ask the author for permission and credit them in `originalAuthor`.
- Don't upload full game files, dumps, keys or save files.
- Going online with a modded console can end in a Nintendo ban. Say so if your mod uses the network.
- Say what you have tested on a console and what you haven't.
