# The King of Fighters ’96 Restored 1.0

This patch restores arcade animation and shortens loading on the Japanese PlayStation port. One disc supports both 2 MB and 8 MB. [Official trailer](https://youtu.be/CFdI_auMHZ4)

## How to patch

1. [Open the builder](https://pepasjc.github.io/kof96-ps1/) or [download KOF96-Restored-v1.0.html](https://github.com/pepasjc/kof96-ps1/releases/download/v1.0/KOF96-Restored-v1.0.html) and open it in a desktop browser. The downloaded page works offline. Both inputs stay on your computer.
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
| King of Fighters '96, The (Japan, Asia) (Track 01) [Restored v1.0] | `673efc3e9a2e4f9460bb103afb407f8bfc2a749f` |
| King of Fighters '96, The (Japan, Asia) | `d3451985752eb5a5cd541e1724f73ae92578d613` |
| King of Fighters '96, The (Japan, Asia) [Restored v1.0] | `9fc54222bfe99425de8a425e134fc1c296cefd68` |

Builder SHA-256 `f5dc3689e14a979ef7c682874bc6081ab4502f6ff52039d2f4a4ed03615748b6`

[Disc setup and troubleshooting](SETUP.md) · [Release notes](RELEASE_NOTES.md) · [Changes in 1.0](CHANGELOG.md)

## Documentation

| Reference | Contents |
| --- | --- |
| [engine.md](docs/engine.md) | Original executable, overlay addresses, match state, animation and drawing |
| [architecture.md](docs/architecture.md) | Boot sequence, resident memory map, hook targets and expansion RAM |
| [patch.md](docs/patch.md) | Changes by game mode, overlay and option |
| [sprites.md](docs/sprites.md) | Bank format, sizes for all 29 fighters, relocation rules and a disc inspection script |
| [compression.md](docs/compression.md) | DSM1 and DSM2 stream formats, decoder dispatch and scratchpad layout |
| [loading.md](docs/loading.md) | Disc layout, transfer order, cache checks and the PRIVATE loader |
| [audio.md](docs/audio.md) | CD playback by mode, sector capture, resume conditions and loop points |
| [achievements.md](docs/achievements.md) | Unlock conditions, points, popup and memory card format |
| [performance.md](docs/performance.md) | Timing boundaries, capture indices and frame accounting |
| [testing.md](docs/testing.md) | File checks, test coverage, hardware results and visual checks |

## Runtime source

[hooks/](hooks/) contains the C and MIPS code that runs on the PlayStation. [patches/](patches/) contains assembly listings for 39 edits to the executable and five overlays. The [source guide](patches/README.md) maps the files to the game and explains how to inspect a patch.

The Python build tools and shared libraries remain private until pepa-tools is public. Use the [browser builder](https://pepasjc.github.io/kof96-ps1/) to patch a disc.
