# CD audio reference

[Technical documentation](../README.md#documentation) · [Release 1.0](../CHANGELOG.md)

Tracks 02–41 contain the original 44.1 kHz stereo audio. The merged image preserves all audio sectors. The split CUE refers to the original 40 audio files.

## Contents

- [Playback by mode](#playback-by-mode)
- [Position capture](#position-capture)
- [Resume conditions](#resume-conditions)
- [Loop points](#loop-points)

## Playback by mode

| Mode | What happens between rounds |
| --- | --- |
| Single Play, 2 MB or 8 MB | The same two fighters stay in memory. The current stage song can keep playing. |
| Team Play, 2 MB | The drive pauses the song to fetch the incoming fighter. The game attempts to resume from the saved sector. |
| Team Play, 8 MB | Both teams are already available. The track plays through the change of opponent. |

## Position capture

`TRACK_LBA` at `0x8004E350` contains INDEX 01 sector positions. Before stopping a stage track, `save_stage_pos` converts the CD position at `0x800518F0` to an LBA. It updates the saved track and sector only inside the current track’s half-open range.

<details>
<summary>hooks/kof96_inflate_wrap.c · L130–138</summary>

```c
static void save_stage_pos(u8 trk) {
    if (is_stage_track(trk) && trk < CDDA_NUM_TRACKS) {
        u32 cur_lba = (u32)fn_CdPosToInt((const void *)0x800518f0);
        if (cur_lba >= TRACK_LBA[trk] && cur_lba < TRACK_LBA[trk + 1]) {
            g_saved_track = trk;
            g_saved_lba   = cur_lba;
        }
    }
}
```

</details>

## Resume conditions

On a later round, a request for a paired stage track retains the current member of the pair. Track 12, for example, starts 48 seconds into the piece on track 11. If playback is already active, the request returns without a new seek.

After a stop the default target is INDEX 01. A resume requires the same stage track, a nonzero round index, a position after the start and strictly more than 225 sectors (three seconds) remaining. Equality at either boundary selects the track start.

`hooks/kof96_inflate_wrap.c` · L206–210

```c
u32 play_lba = TRACK_LBA[trk];
if (ROUND_NUM != 0 && is_stage_track(trk) && g_saved_track == trk &&
    g_saved_lba > play_lba && g_saved_lba + 225 < TRACK_LBA[trk + 1]) {
    play_lba = g_saved_lba;
}
```

## Loop points

The CD ready callback compares the current position against offsets relative to INDEX 01. For track 11 the first pass includes the introduction. At offset 7,570 the callback requests offset 2,684. The repeated section is 4,886 sectors, or 65.15 seconds at 75 sectors per second.

A busy drive can retry the nonblocking command on a later report. One-shot tracks use the pause path. These per-track loop offsets are independent of the position saved during a fighter load.
