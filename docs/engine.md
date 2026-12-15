# Engine reference · SLPS-00834

[Technical documentation](../README.md#documentation) · [Release 1.0](../CHANGELOG.md)

Original Japanese PlayStation disc. Addresses are cached MIPS virtual addresses. Multi-byte fields are little-endian unless stated otherwise. See [architecture.md](architecture.md) for the restored executable.

## Contents

- [Executable and overlays](#executable-and-overlays)
- [Match state](#match-state)
- [Fighter memory](#fighter-memory)
- [Animation and drawing](#animation-and-drawing)
- [Round transition](#round-transition)

## Executable and overlays

The disc boots `SLPS_008.34`. Its PS-X EXE header specifies a load address of `0x80010000`, a payload of `0x41800` bytes and an entry point of `0x8003B9B8`. For a resident instruction at address A, the byte offset in that file is `A − 0x80010000 + 0x800`. The first 2,048 bytes are the executable header.

For an unpacked overlay, subtract the load address from the program counter. For example, `0x801C9220` is byte `0xDB28` of `GAMES.BIN`. Identify the active overlay before setting a breakpoint. Several files reuse the same address.

| File | Load address | Role |
| --- | --- | --- |
| `PROGRAM/GAMESEL.BIN` | `0x801BB6F8` | Mode selection |
| `PROGRAM/TEAMSEL.BIN` | `0x801DB334` | Character and order selection |
| `PROGRAM/GAMES.BIN` | `0x801BB6F8` | Match setup and round changes |
| `PROGRAM/DEMOMAIN.BIN` | `0x801DB334` | Title menu |
| `PROGRAM/EX_DATA.BIN` | `0x801DB334` | PRIVATE move viewer |
| `PROGRAM/GAME.BIN` | `0x801DB334` | Active fight and result processing |

## Match state

| Address | Size | Meaning |
| --- | --- | --- |
| `0x8004BAC4`, `0x8004BAC5` | One byte each | Loaded graphics IDs. Zero-based character number plus one, or `0xFF` for an invalid slot. |
| `0x8005EF2C` | 32 bits | Game update counter used to synchronize inputs |
| `0x8005EF50`, `0x8005F130` | Object bases | Player one and player two |
| `0x8005EF8A`, `0x8005F16A` | 16 bits each | Active fighter number at object offset `0x3A` |
| `0x80087968` | 8 bits | Mode. Single Play is 0, Team Play is 1, Survivor is 5. |
| `0x80160280` | 8 bits | Round index, starting at zero |
| `0x8019AE03`, `0x8019AE17` | Three bytes each | Team lists read by the preload routine |

| Address | Access | Meaning |
| --- | --- | --- |
| `0x8005EF04` | byte, low nibble | Stage number. Mexico is `02` |
| `0x8005F08C`, `0x8005F26C` | signed halfwords | Current P1 and P2 health at object offset `+0x13C`. Full health is 103 |
| `0x80160764`, `0x8016076C` | signed halfwords | P1 and P2 health used by the result handler |
| `0x80160290` | byte | Boss availability flag read by TEAMSEL |
| `0x800518F0` | CD position | Current playback position |
| `0x800518F8` | byte | Track number |

Roster IDs run from `00` to `1C`. File and object IDs are zero-based. The loader adds one to form the graphics ID. Ryo is object `06`, graphics ID `07`, directory `PLAYER/P06`. See the [roster](sprites.md#roster).

## Fighter memory

End addresses are exclusive.

| Region | Start | End | Bytes |
| --- | --- | --- | ---: |
| P1 graphics | `0x800879A4` | `0x800E6C8C` | 389,864 |
| P2 graphics | `0x800E6C8C` | `0x80145F78` | 389,868 |
| Waiting teammates | `0x80182CA8` | `0x80197298` | 83,440 |

The drawing routines assume a fixed base for each player. Unused space in one slot cannot extend the other. Teammates use independent `Fxx_BK.DAT` banks. For Ryo the waiting bank is 19,552 bytes and the active `F06_HUFF.DAT` is 379,276 bytes. A substitution requires the active bank even if the waiting sprite is already on screen.

## Animation and drawing

| Input | Consumer | Result |
| --- | --- | --- |
| `00xx.ACT` | Animation sequencer | Picture index and duration |
| `00xx.PIC` | Picture lookup | Sprite ID, X/Y placement and flags for each part |
| `Fxx_HUFF.DAT` | Sprite lookup and Huffman decoder | Indexed pixels for the requested part |
| Palette and decoded pixels | Drawing code | Textured primitives for the GPU |

The draw paths at `0x8001DE48` and `0x8001E4C0` select the fighter bank. A picture can reference several parts. A script can hold the same picture for several updates. Counting picture changes therefore measures animation content independently of the update counter.

## Round transition

In `GAMES.BIN`, stores at `0x801C9220` and `0x801C9228` invalidate the two graphics IDs at `0x8004BAC4` and `0x8004BAC5`. The loader then requests both banks, including the winner’s. Switching the drive from CD audio to Track 01 interrupts playback. The [restored loader](loading.md#bank-reuse) checks whether the surviving bank remains usable before scheduling reads.
