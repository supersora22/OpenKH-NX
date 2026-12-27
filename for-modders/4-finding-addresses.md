# 4. Finding addresses

How to find on Switch what is at another address on PC. This is the part that takes the longest.

## Getting ready

1. Get the `main` from your copy of the game. It is an NSO: its three parts are usually compressed with LZ4.
2. Decompress it as it is loaded in memory. That way, a position in the file is an address relative to the base.
3. Open it with Ghidra or IDA, or disassemble it with `capstone`.
4. Open the PC `.exe` next to it.

Check that your `.exe` is the version the mod was made for: Steam and Epic have different addresses.

## What works best, in order

1. **Texts and constants.** Look for an uncommon text or number the function uses.
2. **Who calls it.** If you already know a neighbouring function, follow its calls in both versions.
3. **Its class's table.** Virtual functions are in the same order (with the difference described below).
4. **The order in memory.** Functions from the same source file are usually together and in the same order.

For a **variable**, find a function that uses it and see which address it reads on Switch.

## Before accepting it

- It reads the same arguments before its first call.
- It is called from more or less the same number of places.
- It uses the same fields.
- It isn't just a jump to another function: in that case you have found its caller, not the function.

A wrong address may not fail right away. In Mirage Arena, one that pointed to the function next to it made the hits in duels not count for anyone.

## Differences between the two executables

Seen in BBS:

- **Class tables:** on Switch they have two destructors at the start. From the second entry on, number N on PC is N+1.
- **Fields:** some objects shift. The player's grows by `0x18` bytes from `+0x300` on, and by `0x20` from `+0x3D0` on.
  Those of enemies, weapons and projectiles don't move.
- **Inlined functions:** the Switch compiler puts some of them inside their callers. They have no address of their own, or there are copies
  your hook doesn't see. That is why it is worth comparing the number of calls.
- **Constructors:** on Switch they don't return the object.
- **Small returned objects** (a colour, for example): on Switch they come in a register; on PC, at an address passed by the caller.

## Writing them down

Keep a table, including what you haven't found:

| What it is | PC (Steam) | Switch | How it was checked |
|---|---|---|---|
| Hit received | `23E4E0` | `120C0C` | Same arguments and fields |
| Loading of resource X | `...` | Not found | Feature turned off |

If an address is missing, **turn off that feature of the mod**. Never leave the PC one.

## Switch 2

Once you have the Switch 1 address, you don't have to look for the Switch 2 one: [`addresses.html`](addresses.html) gives it. See [7. Switch 2](7-switch-2.md).
