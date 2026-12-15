# Patch reference · 1.0

[Technical documentation](../README.md#documentation) · [Release 1.0](../CHANGELOG.md)

This index maps each feature to the overlay or data it changes. [Engine](engine.md) describes the original disc. [Architecture](architecture.md) covers installation and memory ownership.

## Contents

- [Title and mode selection](#title-and-mode-selection)
- [Character and order selection](#character-and-order-selection)
- [Fighter conversion](#fighter-conversion)
- [Stage palettes](#stage-palettes)
- [Round transitions](#round-transitions)

## Title and mode selection

| Overlay | Site | Change |
| --- | --- | --- |
| `DEMOMAIN.BIN` | `0x801DB574` | Calls the extended title renderer |
| `DEMOMAIN.BIN` | `0x801DB644` | Dispatches the six menu rows |
| `DEMOMAIN.BIN` | `0x801DBCF0` | Appended title code, starting at original file offset `0x9BC` |
| `GAMESEL.BIN` | `0x801BF1A0` | Mode selection extension and memory card handling |
| `GAME.BIN` | `0x801DCEDC` | Per-update achievement hook |
| `GAME.BIN` | `0x801E396C` | Round result hook |

Cursor 3 enters [Extra Mode](architecture.md#overlay-switching), 4 opens EX Options and 5 opens Achievements. The three switches have independent effects.

| Switch off | Runtime behavior |
| --- | --- |
| Arcade Frames | Load the [bank prefix](loading.md#short-reads) and apply the PlayStation picture substitutions |
| BG Teammates | Bypass teammate loading and drawing. The full fighter set still fits with this option on |
| Ach Popups | Suppress notifications. The [unlock bits and save](achievements.md#save-record) remain active |

## Character and order selection

All sites below belong to `PROGRAM/TEAMSEL.BIN` at `0x801DB334`. Check the instructions in the decompressed overlay.

| Site | Function | Replacement |
| --- | --- | --- |
| `0x801DC414` | Character timer | Jump to portrait update at `0x801DC4D0` with a NOP delay slot |
| `0x801E05A4` | Order timer | Preserve the call to `0x801E0BC4` and jump to input at `0x801E0660` |
| `0x801DCAD8`, `0x801DD134` | P1 and P2 grids | Return 1 in `v0` |
| `0x801E2294` | Portrait selection | Return 1 in `v0` |
| `0x801E2A9C` | Selection table | Return 1 in `v1` |
| `0x801E3738` | Unlock check | Return 1 in `v0` |

The five constant loads replace reads of `0x80160290`. They expose Chizuru (`1B`) and Goenitz (`1C`) for both players. The timer edits bypass the countdown, time display and automatic confirmation.

| Original PS1 | Restored |
| --- | --- |
| ![Countdown at the center of the original screen](images/tech-select.png) | ![Restored roster with Chizuru and Goenitz](images/1.0-select.png) |

## Fighter conversion

The builder reads the Neo Geo program and graphics ROMs. For each fighter it walks 512 animation slots, translates the arcade sequences into the PlayStation action format and preserves the console’s sound cues. A picture entry supplies a sprite number, position and flags. The builder keeps the original PlayStation script when it uses a console-only picture. That includes the two HUD portraits.

| Stage | Output |
| --- | --- |
| Read the [arcade input](../SETUP.md#the-arcade-set-fails-verification) | Big-endian 68000 program and byte-interleaved C-ROM pairs |
| Convert tile data | 16×16 indexed tiles with bitplanes 1 and 2 exchanged |
| Encode the fighter | [DSM2 streams](compression.md) and shared offsets for identical sprite data |
| Lay out the bank | [Picture substitutions and short-read prefix](sprites.md#bank-format) ahead of the arcade-only streams |
| Resolve oversized pairs | [Transfer plans](sprites.md#transfer-plans) stored at explicit disc sectors |

The 29 banks contain 13,486 nonempty entries, an increase of 3,962 over the original. Chang’s sweep uses five distinct body poses versus two on the original disc. The ball is a separate part.

| Step | PS1 | Restored |
| ---: | --- | --- |
| 2 | Crouched | Crouched |
| 3 | Holds the crouch | Foot moving out |
| 4 | Full extension | Full extension |
| 6 | Holds the extension | Foot moving back |

## Stage palettes

Stage `02` (Mexico) uses six eight-byte records at `0x8004C9E4`. The lookup index is `min(round & 7, 5)`. The first RGB triple applies to stage palettes and the next to fighter palettes. The upload hook clears the temporary tint after each transfer. Other stages use the original upload path.

<details>
<summary>hooks/kof96_cosmetic.c · L49–61</summary>

```c
static const int8_t * __attribute__((noinline)) st02_tint_rec(void) {
    if ((*(volatile u8 *)0x8005ef04u & 0x0fu) != 2u) return 0;
    u32 rnd = *(volatile u8 *)0x80160280u & 7u;
    if (rnd > 5u) rnd = 5u;
    return (const int8_t *)0x8004c9e4u + rnd * 8u;
}

void hook_stage_clut_upload(int slot, int start_row, int cnt) {
    const int8_t *rec = st02_tint_rec();
    if (rec) set_clut_tint(rec);
    ((void (*)(int, int, int))(rec ? 0x80024bf4u : 0x800243b0u))(slot, start_row, cnt);
    if (rec) set_clut_tint(0);
}
```

</details>

| PS1 | Restored |
| --- | --- |
| ![Leona and Ryo by the railway crossing in round two](images/tech-mexico-original.png) | ![Amber light on the tracks and both fighters in round two](images/tech-mexico-restored.png) |

## Round transitions

| Configuration | Data path | Audio path |
| --- | --- | --- |
| Single Play | Same active pair | Continue the current stage track |
| Team Play, 2 MB | Validate the winner’s bank and stage the incoming files when space permits | Save the playback sector before reading Track 01 and apply the [resume rule](audio.md#resume-conditions) |
| Team Play, 8 MB | Pin selected fighters before round one and reuse the [expansion cache](architecture.md#expansion-ram) | Continue playback through the fade |

| Round 1 | Round 2 |
| --- | --- |
| ![Kyo and Chizuru in Esaka](images/tech-chizuru.png) | ![Kyo and Leona in Esaka](images/1.0-leona.png) |
