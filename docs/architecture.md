# Patch architecture · 1.0

[Technical documentation](../README.md#documentation) · [Release 1.0](../CHANGELOG.md)

The [split and merged images](../README.md#hashes) have identical Track 01 data. The executable selects its RAM configuration at boot. The [feature reference](patch.md) lists the overlay edits. Source filenames in excerpts refer to the 1.0 build tree.

## Contents

- [Boot sequence](#boot-sequence)
- [Resident memory](#resident-memory)
- [Executable hooks](#executable-hooks)
- [Overlay switching](#overlay-switching)
- [Expansion RAM](#expansion-ram)

## Boot sequence

The restored executable still loads at `0x80010000`. Its payload is `0x95000` bytes. Execution starts at `0x800A4800` for the boot cards. The loader stub at `0x8004F2C0` walks a table of source address, destination address and byte length. It copies the resident code, clears the staging words and calls the BIOS cache flush before executing the copied instructions. The initialization routine clears the temporary stub and returns control to SNK’s entry point at `0x8003B9B8`.

`kof96_init` runs `psx_probe_8mb_default` before accessing expansion RAM. On a positive result it checks the staged code size against the reserved area, copies the extension to `0x807FA000`, flushes the instruction cache and calls the extension initializer.

## Resident memory

The stack reservation word at `0x8004F278` changes from `0x8000` to `0x8580`. The initial stack pointer stays at `0x80200000`. Subtracting the reservation moves the heap ceiling to `0x801F7A80`. Addresses in the last column are exclusive.

| Region | Start | End |
| --- | --- | --- |
| Resident hooks, data and BSS | `0x801F7A80` | `0x801FC240` |
| Shared loader and CD state | `0x801FC400` | `0x801FDCC0` |
| Remaining space up to the initial stack pointer | `0x801FDCC0` | `0x80200000` |

The shared state block starts at `0x801FC400`. These offsets apply during gameplay. Extra Mode temporarily uses the start of this block for a backup.

| Offset | Length | Use |
| --- | ---: | --- |
| `+0x000` | 448 | 28 cache entries |
| `+0x1C0` | 1,664 | Two 832-byte parameter backups |
| `+0x840` | 128 | Loader and playback state |
| `+0x8C0` | 4,096 | Two 2,048-byte palette backups |

Selected fields relative to **`0x801FCC40`** (the scalar block in `kof96_state.h`).

| Offset | Type | Meaning |
| --- | --- | --- |
| `+0x14`, `+0x18` | u32, u8 | Saved CD sector and track |
| `+0x44`, `+0x4C` | u32[2] each | Base and end of each live bank |
| `+0x54`, `+0x56` | u8[2] each | Full bank loaded, picture substitutions applied |
| `+0x60` | pointer | Round staging buffer, zero when inactive |
| `+0x64`, `+0x68` | u32 | Staged first and exclusive end LBAs |
| `+0x79` | u8 | Preload state, 0 menu, 1 first round, 2 match |
| `+0x7C`, `+0x7E` | u8[2] each | Slot graphics IDs and masks of occupied overflow regions |

## Executable hooks

Each site below contains a MIPS jump or jump-and-link in the released executable. The target is the first instruction of the replacement routine. To decode a jump in this address range, mask the instruction with `0x03FFFFFF`, shift left two bits and add `0x80000000`.

| Site | Target | Purpose |
| --- | --- | --- |
| `0x8001B1D0` | `0x801F88D8` | Read a game file |
| `0x8001D518` | `0x801F7B1C` | Choose the fighter pair layout |
| `0x8002DA20` | `0x801FBB10` | Handle the music stop command |
| `0x8002E438` | `0x801FB8E8` | Decide whether the round needs a music restart |
| `0x8002E51C` | `0x801FA214` | Load the sound banks |
| `0x80032EE0` | `0x801FA514` | Start or resume CD audio |
| `0x800330F8` | `0x801FB720` | Save the current sector and stop playback |
| `0x8003B484` | `0x801F97E0` | Dispatch a sprite to DSM2 or the original decoder |

The two drawing paths at `0x8001DE48` and `0x8001E4C0` read fighter pointers instead of assuming a fixed split. The [loader](loading.md) sets those pointers before either path draws the pair.

## Overlay switching

The title dispatch at `0x801DB644` handles the Extra Mode selection. `swap_extra` saves 60 bytes from `0x80011DC0` at `0x801FC400` and switches 83 executable ranges. The PRIVATE viewer reads the original file format using a separate set of disc addresses. The DSM2 decoder stays installed. Both scratchpad slots point to the same fighter model.

The switch table starts at `DEMOMAIN.BIN + 0x29BC` (`0x801DDCF0`). Each record contains a destination and a count of 32-bit words, followed by that many Extra Mode words and the same number of gameplay words. A zero destination terminates the table. The builder excludes the live track table at `0x8004E350`.

Interrupts stay disabled during the copy. The routine invalidates both graphics IDs and flushes the instruction cache before restoring the CPU status register. Reloading the title overlay makes the table available again. The title draw hook checks the marker at `0x801FC440`, reinstalls the gameplay words, restores the achievement state and clears the temporary backup.

## Expansion RAM

| Address range, end exclusive | Contents |
| --- | --- |
| `0x80200000–0x8036A080` | Preloaded common files. The disc groups 220 files in 832 sectors starting at LBA 3491. |
| `0x8036A080–0x807F8000` | Shared space for match data and stage files |
| `0x807F8000–0x807FA000` | Cache metadata |
| `0x807FA000–0x807FE000` | Reserved for the expansion routines |

The preload mask identifies fighters that must stay available for the match. The side-specific masks tell the loader which player scripts it needs for each fighter. A mirror match can therefore share graphics while keeping the scripts for both sides.

<details>
<summary>hooks/kof96_ext8.c · L443–450</summary>

```c
u32 sm0 = 0u, sm1 = 0u;
for (int m = 0; m < 3; m++) {
    sm0 |= (1u << ((const u8 *)0x8019ae03u)[m]);
    sm1 |= (1u << ((const u8 *)0x8019ae17u)[m]);
}
u32 all_cids = sm0 | sm1;
u32 pin_mask = all_cids;
g_ext->team_pin_mask = pin_mask;
```

</details>
