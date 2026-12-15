# Achievement conditions and card format

[Technical documentation](../README.md#documentation) · [Release 1.0](../CHANGELOG.md)

Use the title screen to check progress. Goal numbers match their order in the game. The same save works in both RAM configurations.

## Contents

- [Eligibility](#eligibility)
- [Winning a round](#winning-a-round)
- [Scores and combos](#scores-and-combos)
- [Attack restrictions and taunts](#attack-restrictions-and-taunts)
- [Finishing moves](#finishing-moves)
- [Teams and clears](#teams-and-clears)
- [Runtime state](#runtime-state)
- [Save record](#save-record)

## Eligibility

Enter **Game Start** and choose Team Play, Single Play or Survivor as player one. Both RAM configurations use the same 32 goals worth **455 points**. Versus matches and demos do not count. Leave one free block on the card in slot 1 for the first save.

From the title screen, open **Achievements**. Left and Right move between goals. Circle saves. Cross returns to the title. **EX Options → Ach Popups** controls the alert under the health bars. Turning alerts off still records unlocks.

The result handler checks the active round and the game mode. It reads signed health values at `0x80160764` and `0x8016076C`. A win requires positive P1 health greater than the opponent’s. A perfect KO additionally requires 103 health, opponent health at or below zero and no recorded damage.

## Winning a round

| No. | Name | Points | Condition |
| --- | ---: | ---: | ---: |
| 01 | FIRST BLOOD | 5 | Win a round. |
| 02 | PERFECT | 5 | Win by KO at full health without losing health during the round. |
| 03 | ONE MAN ARMY | 10 | Beat the entire opposing team with your first fighter in Team Play. |
| 04 | AGAINST ALL ODDS | 10 | Win with 1 to 5 health units left out of 103. |
| 05 | TRIPLE PERFECT | 25 | Sweep the team with three perfect KOs. |

## Scores and combos

| No. | Name | Points | Condition |
| --- | ---: | ---: | ---: |
| 06 | CLASS OF 96 | 5 | Reach 96,000 points. |
| 07 | QUARTER MILLION | 10 | Reach 250,000 points. |
| 08 | HIGH SCORE | 25 | Reach 500,000 points. |
| 09 | CHIZURU CLAN | 5 | Land a combo of at least 7 hits. |
| 10 | YAGAMI CLAN | 10 | Land a combo of at least 18 hits. |
| 11 | KUSANAGI CLAN | 25 | Land a combo of at least 25 hits. |

## Attack restrictions and taunts

| No. | Name | Points | Condition |
| --- | ---: | ---: | ---: |
| 12 | BOXING CLUB | 10 | KO using only light punches for damage. |
| 13 | KICKBOXING | 10 | KO using only light kicks for damage. |
| 14 | HEAVYWEIGHT | 10 | KO using only heavy attacks for damage. |
| 15 | SHOWBOAT | 15 | Taunt five times in the same round and finish with a perfect KO. |

Only attacks that reduce enemy health contribute to the attack mask. A timeout cannot satisfy a restricted-attack KO.

## Finishing moves

| No. | Name | Points | Condition |
| --- | ---: | ---: | ---: |
| 16 | DESPERATE MEASURES | 5 | Land the KO with a desperation move. |
| 17 | SACRED FLAME | 10 | Finish with Kyo’s Orochinagi. |
| 18 | EIGHT MAIDENS | 10 | Finish with Iori’s Ya Otome. |
| 19 | ARE YOU OK | 10 | Finish with Terry’s Power Geyser. |
| 20 | THUNDERSTRUCK | 10 | Finish with Benimaru’s Raikouken. |
| 21 | V SLASHER | 10 | Finish with Leona’s V Slasher. |
| 22 | RAGING STORM | 15 | Finish with Geese’s Raging Storm. |

The last damaging hit determines the finish. One KO can satisfy both the general special finish and the character-specific condition.

## Teams and clears

| No. | Name | Points | Condition |
| --- | ---: | ---: | ---: |
| 23 | THE KING OF FIGHTERS | 10 | Clear Team Play. |
| 24 | LONE WOLF | 10 | Clear Single Play. |
| 25 | SNK ALL STARS | 15 | Clear Team Play with Kyo, Terry and Ryo. |
| 26 | BOSS TEAM | 15 | Clear Team Play with Geese, Krauser and Mr. Big. |
| 27 | OROCHI BLOOD | 15 | Clear Team Play with Iori, Leona and Goenitz. |
| 28 | THREE SACRED TREASURES | 15 | Clear Team Play with Kyo, Iori and Chizuru. |
| 29 | GOD SLAYER | 25 | Score a perfect KO against Goenitz in the final battle. |
| 30 | SURVIVOR | 25 | Clear Survivor. |
| 31 | ONE CREDIT | 25 | Clear Team Play without continuing. |
| 32 | KING OF KINGS | 50 | Clear Team Play at level 8 without continuing. |

## Runtime state

The achievement block starts at `0x80011DC0`. Goal number `n` maps to bit `n − 1` in the 32-bit unlock word.

| Relative offset | Field | Use |
| --- | --- | --- |
| `+0x00` | bits | Unlocked goals |
| `+0x04` | pending | New goals for the menu |
| `+0x08` | saved | Last confirmed unlock mask |
| `+0x14` | toast | Popup countdown |
| `+0x15` | dirty | Unconfirmed card changes |
| `+0x16` | card | Card status |
| `+0x22`, `+0x23` | silent, current | Suppress alerts, active goal index |
| `+0x24` | queue | Notifications awaiting display |
| `+0x28`, `+0x29` | autosave, attempted | Menu and round write attempts |

Already unlocked bits are removed before queueing. Multiple conditions can set bits during one result. Muting the popup only affects the queue.

<details>
<summary>hooks/kof96_ach.c · L14–21</summary>

```c
mask &= ~a->bits;
if (!mask) return;
a->bits |= mask;
a->pending |= mask;
a->dirty=1;
a->autosave=0;
a->attempted=0;
if (!a->silent) a->queue |= mask;
```

</details>

## Save record

The file is `BISLPS-00834K96A`, displayed as `KOF96 ACHIEVEMENTS`. It occupies one memory card block. The round update opens the file by name, reads 128 bytes at offset 512 and checks the record before merging the two sets of flags. It then reads the written values back. Offsets below are relative to the beginning of the card file.

| Offset | 32-bit little-endian word |
| --- | ---: |
| `0x200` | `KF96` (`0x3639464B`) |
| `0x204` | Version 1 |
| `0x208` | Bit 0 is First Blood. Bit 31 is King of Kings. |
| `0x20C` | Unlock word XOR `0xC52B936A` |

Mode selection can create the file. During a later round the automatic write path opens the named record, validates it and merges stored progress with the current bits. The menu can also write pending changes. The dirty flag clears only after a successful readback. Removing or swapping cards must leave unrelated records intact.

<details>
<summary>hooks/kof96_ach.c · L184–193</summary>

```c
if (read_record(fd,r)) {
    a->bits |= r[2];
    r[2]=a->bits;
    r[3]=r[2]^0xc52b936a;
    if (MC_SEEK(fd,512,0)==512 && MC_WRITE(fd,r,128)==128 &&
        read_record(fd,r) && r[2]==a->bits) {
        a->saved=r[2];
        a->dirty=0;
    }
}
```

</details>

| Message | What to do |
| --- | --- |
| `CARD SLOT 1` | Check that the card is present with a free block. Press Circle to save. |
| `UNSAVED` | Progress is in RAM. Press Circle and check the status again. |
| `CHECK CARD IN SLOT 1` | Check the selected card and free space, then retry the save. |
| `INVALID SAVE` | The game rejected the existing record. Keep a backup. The game leaves that file alone. |
| `SAVED ON CARD 1` | The game has a valid slot 1 record with no pending unlocks. |
