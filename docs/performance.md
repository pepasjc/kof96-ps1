# Loading timings and frame accounting

[Technical documentation](../README.md#documentation) · [Release 1.0](../CHANGELOG.md)

The tables measure display refresh intervals between two visible events. BIOS startup, menus and team selection are outside both intervals.

## Contents

- [Loading intervals](#loading-intervals)
- [Capture indices](#capture-indices)
- [Frame accounting](#frame-accounting)
- [Capture reference](#capture-reference)

## Loading intervals

Beetle PSX, 59.826 Hz. Leona faces Yuri in round one. Ryo replaces Yuri in round two. The first interval covers the loading screen. The second includes the fade and setup until the stage reappears.

| Interval | Original | Restored |
| --- | ---: | ---: |
| Leona vs. Yuri, loading screen | 21.91 s | 10.86 s |
| Change of fighter in that run | 16.85 s | 4.55 s |

SwanStation, 59.817333 Hz. The round transition took 6.69 seconds on 2 MB and 0.33 seconds on 8 MB. The latter measures the remaining fade with [preloaded teams](architecture.md#expansion-ram). Compare configurations within one emulator.

## Capture indices

Elapsed seconds = (end index − start index) / refresh rate. Stop the first-load interval when NOW LOADING disappears. Stop the round interval on the first visible stage frame.

| Recording | Start event | Start | End | Refreshes | Rate |
| --- | --- | ---: | ---: | ---: | ---: |
| Original, Beetle PSX | NOW LOADING appears | 4466 | 5777 | 1311 | 59.826 Hz |
| Restored 2 MB, Beetle PSX | NOW LOADING appears | 3809 | 4459 | 650 | 59.826 Hz |
| Original, Beetle PSX | First black frame after the round | 7417 | 8425 | 1008 | 59.826 Hz |
| Restored 2 MB, Beetle PSX | First black frame after the round | 6099 | 6371 | 272 | 59.826 Hz |
| Restored 2 MB, SwanStation | First black frame after the round | 6250 | 6650 | 400 | 59.817333 Hz |
| Restored 8 MB, SwanStation | First black frame after the round | 5815 | 5835 | 20 | 59.817333 Hz |

## Frame accounting

Use the game update counter at `0x8005EF2C` to schedule inputs. Match the stage, players, order and starting state. Stop at the same game update and count display refreshes independently. Report scheduled waits separately from missed updates. A repeated pose can span several updates by design.

The loading captures do not measure sustained gameplay FPS. On 2 MB, disabling BG Teammates can reduce slowdown during Korea Team fights without changing the restored sprite set.

## Capture reference

The pairs below are sampled at equal offsets from each recording’s start event.

**First load, 1,091 refresh intervals after NOW LOADING**

| Original PS1 | Restored · 2 MB |
| --- | --- |
| ![Leona and Yuri still loading](images/tech-first-original.png) | ![Leona and Yuri ready in Mexico](images/tech-first-restored.png) |

**Round transition, 583 refresh intervals after the first black frame**

| Original PS1 | Restored · 2 MB |
| --- | --- |
| ![The original disc is loading Ryo](images/tech-second-original.png) | ![Ryo is ready to fight Leona](images/tech-second-restored.png) |
