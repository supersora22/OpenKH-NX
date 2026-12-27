# 5. Testing and publishing

## Testing the files without a console

OpenKH-NX has a desktop version for Linux or WSL. It builds the mod the same way as the console. From the repository's `code` folder:

```sh
sh tools/build-cli.sh /tmp/openkh-nx-cli
mkdir -p test/mods/kh2 test/juegos/kh2 output
cp -r MyMod test/mods/kh2/
echo MyMod > test/juegos/kh2/mods.txt
OKNX_GAME=kh2 /tmp/openkh-nx-cli build test output <the game's original romfs>
```

`juegos` is the real name of that folder: don't translate it. In BBS, the list of active mods is `test/mods-BBS.txt`.

Check that the number of changed files is the one you expect, and read all the warnings.

## Testing the code without a console

A processor emulator (`unicorn`) lets you run your functions on the game's `main`. It is useful for catching crashes,
but **passing there doesn't prove it works on the console**: drawing, sound and almost all the loading are simulated.

## Testing on the console

1. Back up your save.
2. Remove the `.hed/.pkg` files and `subsdk` modules of other mods from `atmosphere/contents/<ID>/`.
3. First test only your mod. Then, together with the others.
4. Go through the scene changes: entering and leaving a room, dying, going back to the title screen. That is where most mods fail.
5. Also test suspending the console and coming back.

### If it crashes

Atmosphère leaves a report in `/atmosphere/crash_reports/`.

1. Copy the crash address (PC) and the return addresses.
2. Subtract the base of its module from each one. It is in the report.
3. If it falls in `main`, look for that address in the game. If it falls in your `subsdk`, use `llvm-symbolizer` with the `.elf` **from that same build**.

Keep the `.elf` of every version you release: without it you won't know where it failed.

A crash inside the SDK's memory functions usually comes from something that wrote where it shouldn't have much earlier.

### If it does nothing

| Check | Possible cause if it isn't so |
|---|---|
| The `.ips` has the build ID of your `main` | It is for another version of the game |
| The `subsdk` and the `.ips` are from the same build | Mixed versions |
| The folder is the one with the game's ID | You put it in another game of the collection |
| You pressed `+` in OpenKH-NX | The mod is turned on, but not built |

## Publishing

For a mod that works on Switch 1 and Switch 2, see [8. One mod for Switch 1 and Switch 2](8-one-mod-for-both.md).

A public GitHub repository with `mod.yml` at the root. If it has code:

```
mod.yml
README.md
atmosphere/
  contents/010090C022978004/exefs/subsdk2
  contents/010090C022978004/romfs/mymod/config.txt
  exefs_patches/My mod/<BUILD ID>.ips
```

- No file can be over 100 MB. Git LFS doesn't work.
- GitHub's website only accepts 100 files per upload. For more, use GitHub Desktop.
- Don't upload the `.hed/.pkg` files: list the files in `mod.yml`.
- `.txt`, `.ini`, `.cfg`, `.json` and `.toml` files in `romfs` are kept if the user changes them.
- Add the topic **`openkhnx-mod`** to the repository so that it shows up in the app.
- If your main branch is the PC version, put the Switch one in a branch called **`nswitch-mod`**.

In the mod's README, state the original author and their permission, the game version, which other mods it conflicts with and what you have tested on a console.
