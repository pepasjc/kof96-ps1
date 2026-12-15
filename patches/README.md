# PlayStation patch sites · SLPS-00834 · 1.0

The release build generates these edits when it links the hooks. The listings here express the same instructions in GNU MIPS assembly with the final addresses from 1.0. Each section corresponds to one write. The eight hex digits after .p give the destination address in RAM.

| Listing | Sites | Purpose |
| --- | ---: | --- |
| [SLPS.S](SLPS.S) | 18 | File reads, sound, fighter banks, sprite decoding, stack reservation and memory copy |
| [TEAMSEL.S](TEAMSEL.S) | 7 | Boss selection and both countdowns |
| [DEMOMAIN.S](DEMOMAIN.S) | 2 | Title drawing and menu dispatch |
| [GAMESEL.S](GAMESEL.S) | 3 | Mode selection and memory card handling |
| [GAMES.S](GAMES.S) | 7 | Fighter reuse, stage reload, lighting and teammates |
| [GAME.S](GAME.S) | 2 | Achievement updates and round results |

## Inspect a site

For example, the character timer starts at 0x801DC414. Subtract the TEAMSEL.BIN load address of 0x801DB334 to get offset 0x10E0 in the unpacked overlay. The replacement jumps to the portrait update at 0x801DC4D0 and executes a NOP in the delay slot.

```sh
mipsel-none-elf-as -EL -march=r3000 -o teamsel.o TEAMSEL.S
mipsel-none-elf-objdump -d -j .p801DC414 --adjust-vma=0x801DC414 teamsel.o
```

For SLPS_008.34, subtract 0x80010000 and add the 0x800-byte executable header. For compressed overlays, [unpack the K96Z stream](../docs/loading.md) before comparing bytes. Some sections replace a single call and keep the instruction already in its delay slot. Only the bytes within each section belong to the edit.

The jump targets assume the [1.0 memory layout](../docs/architecture.md). Applying these sections alone to an original disc would leave calls pointing to missing routines. The [HTML builder](https://pepasjc.github.io/kof96-ps1/) installs the linked code and rebuilds the disc layout.

## Hook sources

| Subsystem | Files |
| --- | --- |
| Boot and shared state | [Startup](../hooks/kof96_boot.S), [state layout](../hooks/kof96_state.h) |
| Files and fighter banks | [Resident loader](../hooks/kof96_hooks.c), [8 MB cache](../hooks/kof96_ext8.c) |
| Decoding | [DSM2](../hooks/kof96_sprdec.S), [DEFLATE wrapper](../hooks/kof96_inflate_wrap.c) |
| Presentation | [Stage palettes and teammates](../hooks/kof96_cosmetic.c), [CD audio loops](../hooks/kof96_cdda_loop.c) |
| Menus | [Title and EX Options](../hooks/kof96_exopt.c), [mode selection](../hooks/kof96_modesel.c) |
| Achievements | [Round checks](../hooks/kof96_ach.c), [save state](../hooks/kof96_ach.h), [menu](../hooks/kof96_ach_menu.h), [goals](../hooks/kof96_goals.inc) |
| Optional diagnostics | [Watchdog](../hooks/kof96_diag.c), [markers](../hooks/kof96_diag.h). The release disables the watchdog. |

The hook sources depend on the RAM probe and DEFLATE implementation from pepa-tools. The build generates stock_sizes.h, dynamic_banks.h and cdda_loops_table.h, assigns linker symbols and packs the overlays. Those dependencies and the Python tools are outside this snapshot.
