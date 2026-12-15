1.0.1 fixes the grey vertical streaks during Goenitz's close-range desperation move. [Changes](CHANGELOG.md)

## How to patch

1. [Open the builder](https://pepasjc.github.io/kof96-ps1/) or [download KOF96-Restored-v1.0.1.html](https://github.com/pepasjc/kof96-ps1/releases/download/v1.0.1/KOF96-Restored-v1.0.1.html) and open it in a desktop browser. The downloaded page works offline. Both inputs stay on your computer.
2. Select the Japanese PlayStation disc (SLPS-00834, Redump). For the arcade input, choose either the parent set `kof96.zip` or the NeoSD image `kof96.neo`. Leave the ZIP compressed. The builder checks both program ROMs and all eight graphics ROMs.
3. Download and extract the ZIP. It contains the patched BIN and its CUE. Keep both filenames unchanged.

| Disc layout | What to save |
| --- | --- |
| One BIN with 41 tracks | Open the extracted CUE in your emulator. |
| Separate tracks | Select Track 01. Put the new BIN and CUE beside the original audio tracks 02 through 41, keeping their Redump names. Open the new CUE. |
| PSIO | Use the merged image. Download the CU2 separately and place it beside the extracted BIN on the SD card. |

## Known issues

- On PS2 with POPStarter through OPL, music can slow down during character selection. It returned to normal speed in fights during testing.
- On a 2 MB PlayStation, fights against the Korea Team can slow down with teammates visible. Turning off **BG Teammates** in **EX Options** can help.

## Hashes

| BIN | SHA-1 |
| --- | --- |
| King of Fighters '96, The (Japan, Asia) (Track 01) | `b95eef854a98c028ef338d069010d71b3081dc17` |
| King of Fighters '96, The (Japan, Asia) (Track 01) [Restored v1.0.1] | `546408c054eda3113e43ee9d6e53bec6e1887c54` |
| King of Fighters '96, The (Japan, Asia) | `d3451985752eb5a5cd541e1724f73ae92578d613` |
| King of Fighters '96, The (Japan, Asia) [Restored v1.0.1] | `1f8032be0f11442ebcdbba204b25e007136278e0` |

Builder SHA-256 `dfe0f089bc5bb92d9038017664fd34e0d5580f47f6a0e678b3a55c5efc13804b`
