# Verifying the 1.0 release

[Technical documentation](../README.md#documentation) · [Changes in 1.0](../CHANGELOG.md)

These checks distinguish file integrity, emulator coverage and play on the MiSTer PSX core. The [release hashes](../README.md#hashes) identify the two output formats.

## Contents

- [Check the files](#check-the-files)
- [Automated coverage](#automated-coverage)
- [Boot and hardware coverage](#boot-and-hardware-coverage)
- [Play-through checklist](#play-through-checklist)
- [Visual checks](#visual-checks)
- [Reporting a problem](#reporting-a-problem)

## Check the files

1. Check the SHA-1 of the input and output against the README. A merged BIN and Track 01 have different hashes. The restored Track 01 is exactly the first 40,696,656 bytes of the restored merged BIN.
2. For a split disc, put all 40 original audio tracks beside the generated CUE. Resolve each FILE entry relative to the CUE folder. For a merged disc, all 41 tracks refer to one BIN.
3. For PSIO, check that the merged BIN and CU2 have identical basenames. Compare the Track 02 addresses with the [disc layout](../SETUP.md#why-do-the-cue-and-cu2-times-differ).
4. Run the [read-only layout example](sprites.md#check-a-layout-on-the-disc) on either BIN. The final three numbers should be `369392 80116 376`.

## Automated coverage

| Layer | Passed | Failed | Skipped | What it covers |
| --- | ---: | ---: | ---: | --- |
| Unit | 29 | 0 | 0 | Build logic, input validation and release format |
| Build | 95 | 0 | 0 | Disc contents, bank placement, linked routines and release sheets |
| Emulator scenarios | 22 | 0 | 0 | In-game transitions, menus and save behavior |

| Builder input | Expected result |
| --- | --- |
| Track 01 with either arcade ZIP or NeoSD | Identical patched Track 01 and split CUE |
| Merged BIN with either arcade ZIP or NeoSD | Identical merged BIN, CUE and optional CU2 |
| NeoSD with one altered graphics byte | Reject the input before producing a download |

The Node harness opens each of the four output ZIPs and checks the BIN hash and the filename in the CUE. The CU2 downloads are separate.

## Boot and hardware coverage

| Platform | Coverage |
| --- | --- |
| Emulator, OpenBIOS, SCPH-5000 and SCPH-5500 | Both CUE layouts reached character selection. |
| Emulator, PRIVATE | Kyo, Goenitz and Iori in sequence. Three moves per fighter, each compared with the idle pose at the same elapsed time. |
| PlayStation with PSIO | PRIVATE loaded with the original file loader. Character selection in this viewer takes longer. |
| PS2 with POPStarter | Gameplay and in-match audio checked. See [known issues](../README.md#known-issues) for character selection. |
| PS3 | Gameplay smoke test. |
| MiSTer PSX_20260807, earlier 1.0 build | 2 MB and 8 MB, Team VS. Kyo against Chizuru, then Leona in the next round. |

## Play-through checklist

| Where | What to check |
| --- | --- |
| Character and order selection | Wait past the original countdown. Confirm that neither screen automatically chooses for you. Select Chizuru and Goenitz. |
| Chang’s sweep | Compare Arcade Frames off and on. Look for the intermediate leg positions and the separate iron ball. Check both HUD portraits. |
| Mai against Chang, 2 MB | Leave teammates visible. Play both orders. Follow the winner into the next round and through the victory text after the match. |
| Mexico | Compare the clouds, rails and fighter colors across rounds. |
| Team Play, 2 MB | Listen for the music to resume after the next fighter loads. The [resume rule](audio.md#resume-conditions) has an exception near the end of the song. |
| Team Play, 8 MB | Check that the music continues through the fade and the next fighter enters without a loading screen. |
| Single Play | Listen for continuity between rounds with the same fighters. |
| Achievements | Win a round in single-player Team Play. Check First Blood, wait for SAVED ON CARD 1, then cold boot with the same card. Verify the unlock persists and a second win gives no duplicate alert. |
| Extra Mode → Private | View Kyo, Goenitz and Iori without resetting. Scroll through the moves and press Circle to play each animation. Return to the title and open Achievements. |
| PSIO | Start the merged image with its CU2, enter a team match and listen for music after the first knockout. |

## Visual checks

<details>
<summary>Original disc · Team Play</summary>

| Member select with countdown | Active fighter and two teammates | Fight HUD |
| --- | --- | --- |
| ![Leona highlighted with the selection timer at 11](images/tech-select.png) | ![Leona with Ralf and Clark waiting behind her](images/tech-team.png) | ![Leona facing Yuri at the railway crossing](images/tech-fight.png) |

| Round 1 | Round 2, same winner and new opponent |
| --- | --- |
| ![Leona and Yuri on the original loading screen](images/tech-yuri.png) | ![Leona and Ryo on the next loading screen](images/tech-ryo.png) |

</details>

<details>
<summary>Restored disc · EX Options and projectile animation</summary>

![EX Options on MiSTer with 2 MB](images/1.0-options.png)

| Mai releases the fan | Projectile in flight | Hit on Chang |
| --- | --- | --- |
| ![Mai throws her fan](images/tech-mai-245.png) | ![Mai’s fan crossing the stage toward Chang in Korea](images/tech-mai-265.png) | ![The fan hits Chang](images/tech-mai-280.png) |

</details>

## Reporting a problem

Include the output SHA-1, console or emulator and version, RAM size, mode, both teams in order, stage, round and EX Options. For a sound problem, say whether the song paused, restarted or stayed silent. For a save problem, include the exact message on the Achievements page. A screenshot can identify the matchup without sharing a disc image or memory card.
