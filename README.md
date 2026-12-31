# OpenKH-NX 0.9.7

By **supersora22**.

An OpenKH mod manager for **Kingdom Hearts**, **Kingdom Hearts II** and **Birth by Sleep** (KINGDOM HEARTS HD 1.5+2.5 ReMIX, native Switch version).
It reads the same `mod.yml` files as the PC Mod Manager and builds the mods on the console itself.

> Unofficial fan project, not affiliated with or endorsed by Square Enix, Disney or Nintendo.
> I'm not part of the original OpenKH team either: this is a separate project based on their work, so please don't
> report its problems to them.
> You need your own copy of the game and a Switch with Atmosphère, or a Switch 2 with kaiHEN ([see below](#switch-2-kaihen)).

## Getting started

1. Download `openkh-nx.nro` from [Releases](https://github.com/supersora22/OpenKH-NX/releases) and copy it to `/switch/openkh-nx/` on the SD card. The app creates the other folders.
2. Hold **R** on the KINGDOM HEARTS icon until the homebrew menu appears, and open OpenKH-NX.
   The first time it asks "Read the collection's files?". If you accept, close everything and open it again the same way.
3. Choose the game with the D-pad (left or right). The three games are always shown at the top.
4. Get some mods, in any of these ways:
   - In the Download tab (`ZL`/`ZR`), straight from GitHub. Press `X` to search.
   - Copy them to `/switch/openkh-nx/install/` as `.zip`, `.bbspcpatch`, `.kh1pcpatch` or `.kh2pcpatch`, then use Download > Install mods from .zip.
   - Copy them already unzipped to `/switch/openkh-nx/mods/bbs/<mod>/`, `mods/kh1/<mod>/` or `mods/kh2/<mod>/`.
5. Turn mods on with `A`, sort them with `L`/`R` and press `+` to build (or `-` > Apply the mods).
6. Leave the app and start the game normally, without holding R.

You need to open the app with R every time you want to apply changes with `+`. Playing and downloading mods don't need it.
If you change mods often, turn on Settings > Keep the originals, and you will be able to apply them from the Album too.

Each game has its own mods, profiles and list, and applying one doesn't touch the others.

**Don't hold R when entering a game from the collection's own menu:** it can hang the console.

If two mods change the same file, the one higher in the list wins, as on PC. The app marks the mod that loses something with
"Conflict"; `X` shows which files they are and who wins.

## Switch 2 (kaiHEN)

There is a separate app, `openkh-nx2.nro`, for the **native Switch 2 version** of the collection. Both can be on the same SD card: they don't share anything.

> **Experimental.** The technique has been tried on a console, but the finished app hasn't yet.

1. Copy `openkh-nx2.nro` from [Releases](https://github.com/supersora22/OpenKH-NX/releases) to `/switch/openkh-nx2/`. It needs kaiHEN with LayeredFS working.
2. Hold **R** on the KINGDOM HEARTS icon until the homebrew menu appears, and open it. If the game starts instead, close it and do it again: kaiHEN needs that the first time.
3. Get mods and turn them on as above, and press `+`.
4. The first time it asks you to open the game once. Do it without R and wait for the title screen; it can stay black for a while. Then close the game, open the app again and press `+`.
5. Start the game normally.

Homebrew can't read the games there, so the app installs a small module that each game loads. It copies to the SD card only the original files your
mods use, and gives the game the modified ones. Step 4 is only needed again for mods that change other files, or if the game is updated.

What is different:

- Everything is in `/switch/openkh-nx2/`: mods in `mods/<game>/`, what it builds in `games/<game>/out/` and the originals in `games/<game>/originals/`.
- The mods' loose files go to kaiHEN's folders, `/kaihen/contents/0400b08022a58000/` and `/kaihen/exefs_patches/`. The three games share the first one.
- The module is `/kaihen/contents/0400b08022a58000/exefs/subsdk9`. If you stop using the app, use Remove all mods in each game and delete that file.
- `games/<game>/module.txt` says what the module did the last time the game was opened.
- File mods are the same for both consoles. Mods with code (`subsdk`, `.ips`) need a build for each one, see [Publishing your mod](#publishing-your-mod-on-github).
- It can't extract game files.

## Language

English and Spanish. The app uses the console's language (English if it isn't Spanish), and you can change it in
Settings > Idioma / Language.

To add another one, copy `code/source/languages/es.inc`, translate the second column, register it in `code/source/core/lang.cpp`
and check that nothing is missing with `code/tools/languages.py`.

## Updates

When it opens, the app checks GitHub for a new version of itself and of the mods you installed from there. Without a connection it skips it.

- **The app:** a window asks if you want to install the new version. You can also use Settings > Update the app.
- **The mods:** the ones to update are marked "New version" in the Mods tab, with a green dot on their game. Select one, press `−` and choose
  Update the selected mod, then apply it with `+`. The same menu has Look for updates.

Your mods, profiles and settings are kept.

## Profiles

The Profile tab keeps different sets of mods: which ones are on, their order and their options.

| Button | What it does |
|---|---|
| `A` | Uses the profile, and asks if you want to apply it |
| `X` | Creates an empty one |
| `Y` | Copies the selected one |
| `R` | Renames it |
| `−` | Deletes it |

Whatever you change in the Mods tab is saved only in the active profile. The game's save files are shared by all of them.

## Publishing your mod on GitHub

A mod is a public repository with this layout (the same as OpenKH, plus `atmosphere` and `kaihen`):

```
mod.yml          title, author, description, game: bbs, kh1 or kh2, and assets
icon.png         optional
preview.png      optional
assets/...       the files mod.yml refers to
atmosphere/      optional, Switch 1 only
  contents/010090C022978004/exefs/subsdk2
  contents/010090C022978004/romfs/mymod/config.txt
  exefs_patches/My mod/<BUILDID>.ips
kaihen/          optional, Switch 2 only
  contents/0400b08022a58000/exefs/subsdk2
  contents/0400b08022a58000/romfs/mymod/config.txt
```

- The app downloads the main branch, or the one you give with `user/repository@branch`. That way a single repository can hold
  the catalogue in its main branch and one mod in each of the others. In the catalogue: `{ "repo": "your-user/switch-mods@my-mod" }`.
- The app compares the latest commit to know if there is an update. Updating an installed mod downloads only the files that changed; if most of them did, or GitHub doesn't give the file list, it downloads the whole mod.
- GitHub doesn't accept files over 100 MB, and Git LFS files aren't included in the download.
- Don't upload `bbs_*`, `kh1_*` or `kh2_*` `.hed/.pkg` files: list the files in `mod.yml`.
- If you have too many files to list, leave `assets` out and put them in package folders next to `mod.yml`
  (`kh1_first/remastered/...`, `bbs_first/original/...`). This only works in OpenKH-NX, not on PC.
- The `atmosphere` folder uses `010090C022978001` for Kingdom Hearts, `010090C022978003` for Kingdom Hearts II and `010090C022978004` for Birth by Sleep.
- In `atmosphere`, only this collection's `exefs` and `romfs` and `exefs_patches/<name>/*.ips` are accepted.
- Each app only uses its console's folder, so the same repository can have both. On Switch 2, if there is no `kaihen` folder, the loose `romfs` files in
  `atmosphere` are used too, and a mod with code only for Switch 1 can't be turned on.
- What each console takes, and how to build the code of both from one source: [One mod for Switch 1 and Switch 2](for-modders/8-one-mod-for-both.md).
- In `kaihen`, `exefs/subsdk9` is taken by the app's module. All the games of the collection load the modules in `exefs`: check the program ID in yours.
- `.txt`, `.ini`, `.cfg`, `.json` and `.toml` files in `romfs` are treated as settings: if the user changes them, they are kept.

### Getting your mod listed

Add the topic **`openkhnx-mod`** to your repository (on its GitHub page: the gear next to **About** > **Topics**), and the app
shows it in the Download tab. It can take GitHub a few minutes.

- The repository must be public, with `mod.yml` at the root and `game: bbs`, `game: kh1` or `game: kh2` in it.
- You can add the topic `bbs`, `kh1` or `kh2` too: the list loads faster.
- Only use it for mods that work on Switch. If yours is also for PC, keep `openkh-mod` too.
- If your main branch is the PC version, put the Switch one in a branch called **`nswitch-mod`**, with its own `mod.yml` at the root.
  When that branch exists, the app shows and installs it instead of the main one.

Mods with the topic are published by their authors and nobody reviews them. Install only what you trust.

Anyone can also install your mod by typing `user/repository`. To have your own list, create a repository with a
`downloadable-mods.json`:

```json
{ "mods": { "bbs": [ { "repo": "your-user/your-mod" } ], "kh1": [ { "repo": "your-user/your-kh1-mod" } ], "kh2": [ { "repo": "your-user/your-kh2-mod" } ] } }
```

A list can also hide repositories that use the topic: `"hidden": [ "user/repository" ]`, next to `mods`.

Add it in the app in Download > Add a catalogue (it is saved in `/switch/openkh-nx/catalogs.txt`).

## For modders

The [`for-modders`](for-modders/README.md) folder has a guide to porting PC mods to Switch: files, Lua scripts, DLLs, how to find
addresses, how to test and publish, and errors we already know about.

### New .arc files (Birth by Sleep)

If you only change textures or files that already exist in the game, you don't need this.

If your mod adds a new `.arc`, or one with more textures than the original, and the app warns that
"the game doesn't use the HD asset...", download [`texture-table.html`](for-modders/texture-table.html)
and open it in your browser. Drag in your `.arc` and its textures, say which one is which, and use
the file it saves. It needs OpenKH-NX 0.6.4 or later.

Technical details: it is a table placed after the last file in the `.arc`, aligned to 16 bytes.
For each HD texture: its name (32 bytes, 31 characters at most) and the position of its SD texture
inside the `.arc` (4 bytes, little-endian). Any texture that isn't in the table is lost.

## Extracting game files

You don't need to extract anything to use mods: the app reads the game directly. This is for making them.

Settings > Extract game files opens a browser. `A` enters a folder, `X` extracts the selection
(a file, a folder or everything) and `Y` includes or leaves out the HD textures.

Files are saved uncompressed in `/switch/openkh-nx/extracted/<game>/original` and `.../remastered`, with the same
layout OpenKH uses on PC. Extracting all of Birth by Sleep takes about 9.6 GB and 53,000 files. You can cancel and carry on another day.

## What it writes

- **The built mods:** only the game's first package: `bbs_first` in `/atmosphere/contents/010090C022978004/romfs/`, `kh1_first` in
  `/atmosphere/contents/010090C022978001/romfs/`, or `kh2_first` in `/atmosphere/contents/010090C022978003/romfs/`. If you already had one installed by hand, it is kept in the app's `previous` folder, your mods go
  on top of it, and "Remove all mods" puts it back.
- **Each mod's `atmosphere` files:** they are copied to their place. If there was already another file there, it is kept and put back when you remove the mod.
- **Each game's data:** the profiles, state and backups of Kingdom Hearts and Kingdom Hearts II are in `/switch/openkh-nx/juegos/kh1/` and `kh2/`. Birth by Sleep keeps using `/switch/openkh-nx/`.
- **The originals:** with "Keep the originals" on (it is off by default), only the original files your mods use are copied to
  `/switch/openkh-nx/base/usados/`, usually a few MB. It will ask for R again for a mod that uses other files.
  Turning the option off deletes them.
- **The read permission:** it adds the games of the collection to the list of programs homebrew can read, inside `/atmosphere/hbl.nsp`.
  It applies to all your homebrew. The original is kept in `/switch/openkh-nx/hbl-original.nsp`, and you can undo it in
  Settings > Remove the read permission. Updating Atmosphère removes it, and the app will ask again.
  If the homebrew menu ever stops opening, use a PC to copy `hbl-original.nsp` over `/atmosphere/hbl.nsp`.
- **The log:** the result of the last build is in `/switch/openkh-nx/log.txt`.

## Compatibility

| | |
|---|---|
| `copy` (including `type: internal`), `bbsarc` (BBS), `kh1ardresource` (KH1), `multi`, `required`, `platform`, `game` | Yes |
| `remastered/...`, `raw/...`, collections with options | Yes |
| Patches with `bbs_first/original/...`, `kh1_first/original/...` or `kh2_first/original/...` folders | Yes |
| Mods with an `atmosphere` folder (`subsdk`, `.ips`, `romfs`) | Yes, on Switch 1 |
| Mods with a `kaihen` folder | Yes, on Switch 2 |
| PC Lua scripts and DLLs | No: skipped with a warning |
| `binarc`, `kh2msg` (not in Japanese), `imgd`, `imgz`, `fac` (KH2) | Yes |
| `listpatch` (KH2): `trsr`, `item`, `fmlv`, `lvup`, `bons`, `atkp`, `lvpm`, `objentry`, `plrp`, `cmd`, `enmp`, `sklt`, `przt`, `magc`, `btlv`, `vtbl`, `limt`, `memt`, `fmab`, `prty` | Yes |
| `areadatascript`, `spawnpoint`, `bdscript`, `synthpatch` and other tables (KH2) | No: skipped with a warning |
| Private repositories and Git LFS | No |

## Building

Run `build.bat` in `code` (it needs devkitPro's `switch-dev` and `switch-zlib`).
For the Switch 2 version, install [libounce](https://github.com/ouncebrew/libounce) and run `make NX2=1`. The module that the games load is in
`code/module-nx2`; it is already inside the app, and its `build.sh` builds it again.

`code/tools/build-cli.sh` makes a desktop version to test mods without the console.

## Licenses

Based on OpenKH (Apache 2.0): https://github.com/OpenKH/OpenKh. Includes libyaml (MIT), stb (public domain) and
EB Garamond (SIL Open Font License 1.1).
