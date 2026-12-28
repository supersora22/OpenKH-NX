# 6. Known errors

Problems we have already run into, so you don't have to.

## Files

| What happens | Cause | Solution |
|---|---|---|
| A texture doesn't change and there is no error | Misspelled name: a hyphen is missing or the number is from another file | Compare it with the names in the extracted game |
| A menu is empty | That language's file is missing, or the texture isn't in the `.arc` | Change it in every language |
| The new `.arc` has no textures | The table at the end is missing | [`texture-table.html`](texture-table.html) |
| The `.lub` fails or reads garbage | Its size isn't a multiple of 4096 | Pad it with spaces |
| A KH1 model that looks right on PC has missing or stretched triangles | The Switch version only draws strips of its `.cvbl` that start with exactly two vertices without a triangle (`00 10` at `+14` of the vertex) | OpenKH-NX 0.9.5 or later corrects it when it applies the mod. Without the app, repeat the two previous vertices with `00 10` every time a strip is cut |
| KHPCPatchManager crashes with KH2 from Switch | `kh2_first` has a file that isn't in the name lists | Use OpenKH-NX, or the Switch version of KHPCPatchManager |
| Git breaks game files | It converts the line endings | `.gitattributes` with `* -text` |

## Code

| What happens | Cause | Solution |
|---|---|---|
| Crashes at startup | The module touches the game's data too early | Wait for the first frame |
| Crashes at startup | `subsdk` and `.ips` from different builds | Always copy both |
| Crashes when changing rooms | You keep a pointer to an object that was already deleted | Read it again every time |
| Crashes when writing to a table | `604000` to `642000` (BBS) is read-only | Hook the function, don't change the table |
| Crashes when opening a file | Path without `rom:/`, with `\` or with `..` | Clean the path first |
| Crashes after a few seconds, for no clear reason | Small stack: the task that loads BBS scenes has 20 KB | Don't use large local variables there |
| Freezes | You wait with `Sleep(0)` for a lower-priority thread | Sleep for a real amount of time, even a very short one |
| The hook doesn't always run | The function is also inlined in other places | Compare how many callers it has on PC and patch the copies |
| Crashes during a transformation or a round change | An effect is still reading a file that was already unloaded | End the effects before releasing their file |
| No network after suspending the console | The previous connection is no longer valid | Request the network again and open a new socket |

## BBS limits on Switch

- **1023 resources** loaded at once. A mod that adds many files can reach the limit.
- **3264 bytes** of space for code in the executable, shared by all mods.
- **Large textures:** redrawing a 1024×1024 one in a single go cost a 40 ms frame. Spread the work over several frames.
