# Disc setup

Keep the originals in a separate folder. To upgrade from a beta, start again from the original disc.

## The browser rejects the file

Check the BIN size first. Track 01 is 40,696,656 bytes. The complete image is 738,485,664 bytes. If the size matches, check the SHA-1 against the [table](README.md). Convert CHD images back to BIN/CUE before building.

## The game boots without music

Open the generated CUE. For a split disc, open the CUE in a text editor and check that each FILE line names a file in the same folder. The arcade set supplies graphics. The music comes from the 40 audio tracks on the PlayStation disc.

## The CU2 button is missing

The PSIO download appears only when the input is a single BIN containing all 41 tracks. Track 01 alone has no music.

## The arcade set fails verification

Use the parent set for Neo Geo game 214. The builder accepts a MAME or FBNeo ZIP and a NeoSD image such as `The King of Fighters '96.neo`. The filename can vary.

For a ZIP, each SHA-1 below covers one uncompressed entry. In a NeoSD image the program ROMs sit together and the graphics ROMs alternate bytes in pairs. The builder separates those regions and checks the same ten hashes. Renaming a ZIP to `.neo` does not convert it.

| ROM | SHA-1 |
| --- | --- |
| `214-c1.c1` | `f773c4c1f05d58dd37e7bb2ac1d1e0ec43998a71` |
| `214-c2.c2` | `cc31653fe4cb05201fba234e080cb9c7a7592b1b` |
| `214-c3.c3` | `e6f3749d43be0afa9dad7b085cb782ba694252ca` |
| `214-c4.c4` | `ae875052728de33174827705646bd14cf3937b5c` |
| `214-c5.c5` | `7c1a7e50a10a1b082e0d0d515c34135ee9f995ac` |
| `214-c6.c6` | `c8ae001e37224b55d9e4a4d99f6578b4f6eb055f` |
| `214-c7.c7` | `2be95caab76d7af51674f93884330ba73a6053e4` |
| `214-c8.c8` | `6c71a7f08e4044214223a6bf80984582ab5e0328` |
| `214-p1.p1` | `4232d627f1d2e6ea9fc8cf01571d77d4d5b8a1bb` |
| `214-p2.sp2` | `3ae8df682c75027ca82db25491021eeba00a267e` |

## What the builder does

The page contains the build code and compression tables. It reads Track 01 from your PlayStation disc and reconstructs 29 fighter banks using the arcade ROMs. It checks each bank against its SHA-1 and then verifies the whole data track. With a merged BIN it replaces only the first 40,696,656 bytes. Everything from that offset to the end of the image comes unchanged from your disc.

## Why do the CUE and CU2 times differ?

A CD counts 75 sectors per second. For Track 02, index 00 marks the beginning of the gap before the music. Index 01 marks the start of the music. These are the 1.0 positions.

| File | Gap starts | Music starts |
| --- | --- | --- |
| Merged CUE | `03:50:53` | `03:57:25` |
| Split CUE | `00:00:00` | `00:06:47` |
| PSIO CU2 | `03:52:53` | `03:59:25` |

The split CUE restarts the clock at each file. CU2 track addresses include the CD’s initial 150 sectors. All three descriptions give the same gap of 497 sectors. Keep the times as generated.

[Loading and sector layout](docs/loading.md) · [Achievements and memory cards](docs/achievements.md)
