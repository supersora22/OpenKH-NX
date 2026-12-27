# 1. File mods

Textures, voices, music, texts, models and the game's internal scripts. No programming needed.

## Steps

1. **Try the mod as it is.** OpenKH-NX reads OpenKH's `mod.yml` and `.kh1pcpatch`, `.kh2pcpatch` and `.bbspcpatch` patches.
   The PC version of KH1 Spanish Mix works this way, without changing a single file.
2. **Read the warnings** in `/switch/openkh-nx/log.txt` (see the table below).
3. **Convert only what fails**: almost always, BBS textures.
4. **Test it on the console.** A mod that builds doesn't necessarily look or sound right.

## Layout

```
mod.yml
icon.png               optional
preview.png            optional
.gitattributes         with the line: * -text
voice/...              normal files
remastered/...         HD textures and sounds
```

```yaml
title: My mod
originalAuthor: Original author
description: What it does.
game: kh2
assets:
- name: voice/us/event/example.win32.scd
  method: copy
  source:
  - name: voice/us/event/example.win32.scd
- name: remastered/menu/sp/title.2ld/SP_title_2ld1.png
  method: copy
  source:
  - name: remastered/menu/sp/title.2ld/SP_title_2ld1.png
```

- `name` is the name **inside the game**. `source` is the path in your mod.
- `game` can be `kh1`, `kh2` or `bbs`.
- `.gitattributes` keeps Git from changing the line endings of the game's files.

### Turning a patch into a `mod.yml`

A `pcpatch` is a `.zip`. Inside, each file is at `<package>/<type>/<name>`:

| In the patch | `name` in `mod.yml` |
|---|---|
| `kh2_sixth/original/voice/us/x.scd` | `voice/us/x.scd` |
| `kh2_first/remastered/menu/x.2ld/y.png` | `remastered/menu/x.2ld/y.png` |

## OpenKH-NX warnings

| Warning | What it means | What to do |
|---|---|---|
| "not in the game" | That file isn't in the Switch version | Check whether the name is wrong. If it isn't, remove the file |
| "the game doesn't use the HD asset X" | The file exists, but it has no texture or sound with that name | Compare it with the real names (see below) |
| "no HD asset matches" | The same, for all the assets of that file | Same as above |
| Conflict between two mods | Both change the same file | The one higher in the list wins |

**Don't assume a warning is normal.** KH1 Spanish Mix had about 200. Almost all of them were copies that Switch doesn't use,
but two were misspelled names:

| In the mod | Correct |
|---|---|
| `he00_05.img/-24106.dds` | `he00_05.img/-24506.dds` |
| `po01.ard/64d00.dds` | `po01.ard/-64d00.dds` (the hyphen was missing) |

To see the real names: in the app, Settings > Extract game files. The HD ones are saved in `remastered/`.

## Textures

- The name of an HD asset usually contains the position of the SD image inside its file (`-24506.dds`). If you change the
  original file and the images move, those positions change.
- Look at the **bytes** of the file, not at its extension. Some mods have a PNG named `.dds`.

Formats we use in **BBS** on Switch:

| Use | Format | Size |
|---|---|---|
| Maps and models | DXT5 with 6 levels (mipmaps) | Half the PC size |
| Menus | Uncompressed ARGB | Up to twice the SD image (four times for small ones) |

In KH1 and KH2, the mods' textures were copied without converting them.

**The safest option:** extract the original Switch texture and use the same format, size and number of levels.

### New `.arc` files (BBS)

If you add a new `.arc`, or one with more HD textures than the original, it needs a table at the end that says where each one goes.
[`texture-table.html`](texture-table.html) creates it: download it, open it in your browser and drag in your `.arc` and its textures.

## Sound

`.win32.scd` files have the same names on Switch. Inside they use a codec:

| Number | Codec |
|---|---|
| `12` | MS-ADPCM, used by almost all of KH2's scene voices |
| `6` | OGG Vorbis |

Both appear in the original Switch files. **Use the same one as the original file you are replacing.**

To check it:

```python
import struct, sys
b = open(sys.argv[1], 'rb').read()
assert b[:4] == b'SEDB', 'not an SCD'
header, = struct.unpack_from('<H', b, 14)
count, = struct.unpack_from('<H', b, header + 4)
table, = struct.unpack_from('<I', b, header + 12)
for i in range(count):
    p, = struct.unpack_from('<I', b, table + 4 * i)
    size, channels, hz, codec = struct.unpack_from('<4I', b, p)
    print(i, 'channels', channels, 'Hz', hz, 'codec', codec)
```

## BBS internal scripts (`.lub`)

These are the game's own and **have nothing to do with LuaBackend's**. The PC ones work on Switch as they are.
Pad them with spaces to a multiple of 4096 bytes: the game rounds the size up and also reads whatever comes after the end.

## Languages

The game only reads the files of the language in use. If you change a menu with text, change it in every language
(BBS has six), or it will only show in one.

## Videos

They aren't inside the packages but loose in `romfs`. In OpenKH-NX they go in the mod's `atmosphere` folder. KH1 Spanish Mix uses:

```
atmosphere/contents/010090C022978001/romfs/Switch/en/KH1Movie/OPN.mp4
```

They are H.264 High level 4.0, 1920×1080, 29.97 fps, with 48 kHz stereo AAC audio.
Almost all of them are over 100 MB, so they don't fit in a GitHub repository.

## `mod.yml` methods that don't work

OpenKH-NX skips KH2's `areadatascript`, `spawnpoint`, `bdscript` and `synthpatch`, and PC Lua scripts and DLLs, with a warning.
The full, up-to-date list is in its [README](../README.md#compatibility).
