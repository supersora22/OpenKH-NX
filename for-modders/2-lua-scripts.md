# 2. Lua scripts (LuaBackend)

There is no LuaBackend on Switch: a PC `.lua` can't simply be copied over. What you port is **what the script does**.

## Choose the simplest way

| What the script does | How to port it |
|---|---|
| Writes fixed values that are also in a game file (stats, items, prices) | Change that file. In KH2, with `listpatch` |
| Changes a number or an instruction in the code once | `.ips` patch |
| Does something every frame, with conditions | Native module (`subsdk`) |
| Shows your game on Discord (`InitializeRPC`, `UpdateDetails`...) | Remove it: it is PC only |

Always check the files first: they don't depend on addresses and don't break with each version of the executable.

## How to read a script

1. Find `_OnInit` (runs once) and `_OnFrame` (runs over and over).
2. Write down each address, its type and what it holds.
3. Separate the ones that are **relative to the executable** from the ones that come from a **pointer**.
4. Remove what you don't need: Steam or Epic detection, console messages, Discord.

| Function | Address |
|---|---|
| `ReadInt(x)`, `WriteInt(x, v)` | Relative to the executable |
| `ReadInt(x, true)`, `ReadIntA(x)` | Absolute, usually taken from a pointer |

**No PC address is valid on Switch.** How to find the equivalent one: [4. Finding addresses](4-finding-addresses.md).

## Equivalents in C

On Switch you write C or C++. `base` is where the game is loaded.

```c
typedef unsigned char u8; typedef unsigned short u16; typedef unsigned u32; typedef unsigned long u64;
static char *base;

#define BYTE(p)   (*(volatile u8 *)(p))
#define SHORT(p)  (*(volatile u16 *)(p))
#define INT(p)    (*(volatile u32 *)(p))
#define LONG(p)   (*(volatile u64 *)(p))
#define FLOAT(p)  (*(volatile float *)(p))
#define PTR(p)    (*(char *volatile *)(p))
```

| Lua | C |
|---|---|
| `ReadByte(x)` | `BYTE(base + x)` |
| `ReadShort(x)` | `SHORT(base + x)` |
| `ReadInt(x)` | `INT(base + x)` |
| `ReadLong(x)` | `LONG(base + x)` |
| `ReadFloat(x)` | `FLOAT(base + x)` |
| `WriteFloat(x, 1.5)` | `FLOAT(base + x) = 1.5f` |
| `ReadLong(x)` used as a pointer | `PTR(base + x)` |
| `ReadInt(p + 0x10, true)` | `INT(p + 0x10)` |
| `ReadArray(x, n)` | A loop, or `memcpy` |
| `_OnInit` | The module's start function, with care (see below) |
| `_OnFrame` | A hook in a game function that is called once per frame |
| `ConsolePrint` | Debug message with `svcOutputDebugString` |

## Example

The `0xAAAA...` addresses are made up.

PC:

```lua
local Player = 0xAAAAAA

function _OnFrame()
    local p = ReadLong(Player)
    if p ~= 0 and ReadInt(p + 0x31C, true) == 16 then
        WriteFloat(p + 0x1A8, 1.15, true)
    end
end
```

Switch:

```c
#define PLAYER 0xAAAAA8UL           /* the Switch address, not the PC one */

static void every_frame(void) {
    char *p = PTR(base + PLAYER);
    if (!p) return;                 /* without this, the game crashes */
    if (INT(p + 0x31C) == 16)       /* check the fields too: they may have moved */
        FLOAT(p + 0x1A8) = 1.15f;
}
```

It still has to be hooked into the game: see [3. DLLs and code](3-dlls-and-code.md).

## Differences that break a port

- **Reading a bad address crashes the game.** LuaBackend checks the memory before reading. On Switch nobody does: check every pointer.
- **`_OnInit` comes too early.** The module starts before the game, and the game's data doesn't exist yet. Do the work on the first frame.
- **Writing to the code doesn't work.** It is read-only: use an `.ips`. Some data tables are read-only too.
- **Fields move.** An object having its HP at `+0x50` on PC doesn't mean it is there on Switch.
- **The speed isn't the same.** If the script counts frames or uses `SetHertz`, check its timings.
- **Objects are deleted and their memory is reused right away.** Don't keep a pointer from one frame to the next: read it again.

## Switch 2

The method is the same, with other addresses, and the code can be changed without an `.ips`. There is a module ready to fill in: see [Scripts in 7. Switch 2](7-switch-2.md#scripts).
To write the script once for both consoles: [8. One mod for Switch 1 and Switch 2](8-one-mod-for-both.md).
