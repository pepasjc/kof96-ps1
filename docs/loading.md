# Disc layout and fighter loading

[Technical documentation](../README.md#documentation) · [Release 1.0](../CHANGELOG.md)

This page uses Track 01 of the 1.0 release. Sector numbers count from zero. A raw sector is 2,352 bytes and carries 2,048 bytes of file data. The [setup guide](../SETUP.md) explains why the CUE and CU2 clocks differ.

## Contents

- [Track 01 layout](#track-01-layout)
- [Bank reuse](#bank-reuse)
- [Contiguous reads](#contiguous-reads)
- [Stage files and overlays](#stage-files-and-overlays)
- [Short reads](#short-reads)
- [Fighter read sizes](#fighter-read-sizes)

## Track 01 layout

The builder verifies the PlayStation image and the ten required arcade ROM entries. It extracts the data track, reconstructs each fighter and checks the resulting bank against a reference SHA-1. After it applies the executable and overlay changes, it packs the files into the data track and checks the new track hash. For a merged image the builder retains the rest of the original disc beginning at byte 40,696,656.

| LBA range, inclusive | Use |
| --- | --- |
| 3,491–4,322 | Contiguous 8 MB preload group within the regular files |
| 14,317–14,770 | 454 unused sectors after the Extra Mode copies |
| 14,771–17,152 | Eleven [transfer plans and fighter copies](sprites.md#transfer-plans) |
| 17,153–17,302 | Reserved margin before the audio pregap |

The builder writes uncompressed files for the [PRIVATE viewer](architecture.md#overlay-switching) above the regular files. Both loaders share the fighter banks. Track 02 retains its original indexes.

## Bank reuse

The build replaces the two graphics-ID stores in `GAMES.BIN` with NOPs. The assertions check the original instruction words before patching.

`tools/build.py` · L1435–1438

```python
assert struct.unpack_from("<I", games, 0x801C9220 - GAMES_BASE)[0] == 0xA022BAC4
assert struct.unpack_from("<I", games, 0x801C9228 - GAMES_BASE)[0] == 0xA022BAC5
patch_va(games, GAMES_BASE, 0x801C9220, hooks_build.ins(0))
patch_va(games, GAMES_BASE, 0x801C9228, hooks_build.ins(0))
```

The live IDs alone cannot establish whether a bank can be retained. A short bank lacks the arcade-only suffix. A relocated bank may occupy parts of the next fighter’s script buffers. The loader checks the requested pair before attempting single-bank reuse.

`hooks/kof96_hooks.c` · L474–480

```c
if (g_slot_vid[0] == id1 && g_slot_vid[1] == id2) return;

int s1 = find_slot(id1);
int s2 = find_slot(id2);
if ((s1 >= 0) == (s2 >= 0)) return;

int keep_s    = (s1 >= 0) ? s1 : s2;
```

## Contiguous reads

The loader can use the outgoing fighter’s slot to stage a range of incoming files. For `PLAYER/P06` (Ryo) the range is `[5685, 5755)`. It spans 70 sectors or 143,360 payload bytes. The graphics bank follows immediately. If the temporary range does not fit, the loader reads individual files.

| Ryo’s files | Original PS1 | Restored |
| --- | ---: | ---: |
| Sound bank | 9,748 | 5,685 |
| Action script | 9,520 | 5,724 |
| Picture table | 9,531 | 5,727 |
| Waiting animations | 9,534 | 5,729 |
| Sound program | 9,798 | 5,751 |
| Fighting sprites | 9,544 | 5,755 |

## Stage files and overlays

`K96Z` wraps a raw DEFLATE stream. The 16-byte little-endian header uses `<IIIHH` for magic, uncompressed length, padded compressed length, slack and a reserved zero. The encoder pads the stream to an even length for halfword loads. It checks the saving threshold and simulates in-place expansion to prevent writes from overtaking unread data.

`tools/build.py` · L265–270

```python
co = zlib.compressobj(9, zlib.DEFLATED, -15)
comp = co.compress(raw) + co.flush()
if len(comp) & 1:
    comp += b"\x00"  # 2-byte aligned for inflate_asm.S lhu
if len(comp) + 16 + min_save > len(raw):
    return None  # Must save at least min_save bytes (1-2 sectors)
```

## Short reads

With Arcade Frames disabled, the loader requests only the prefix containing the PlayStation remap and all referenced streams. The remainder of the file stays on disc. The prefix and full bank use the same starting LBA.

`hooks/kof96_hooks.c` · L448–451

```c
u32 lba = resolve_path(HUFF_PATHS[id], loc, out_size);
if (g_arcade_frames_off && id && id < sizeof stock_bytes / sizeof *stock_bytes)
    *out_size = stock_bytes[id];
return lba;
```

## Fighter read sizes

**PS1** gives the original file length. **On** is the complete DSM2 bank. **Off** is the prefix the loader requests with Arcade Frames disabled. The prefix includes the picture substitutions and the drawings used by those substitutions. All three sizes refer to one fighter. They exclude sound, scripts, palettes and the waiting teammate graphics.

Sector saving = `ceil(On / 2048) − ceil(Off / 2048)`. For Leona the request drops from 195 to 122 sectors. Seek time and cache hits are independent of this count.

| Fighter | PS1 | On | Off | Sectors saved |
| --- | ---: | ---: | ---: | ---: |
| Kyo | 389,868 | 377,608 | 255,956 | 60 |
| Benimaru | 371,620 | 252,392 | 219,728 | 16 |
| Daimon | 387,568 | 308,788 | 220,212 | 43 |
| Terry | 376,068 | 301,648 | 240,736 | 30 |
| Andy | 388,196 | 313,572 | 252,468 | 30 |
| Joe | 359,324 | 288,252 | 218,580 | 34 |
| Ryo | 379,276 | 263,720 | 232,192 | 15 |
| Robert | 378,628 | 249,188 | 227,512 | 10 |
| Yuri | 375,252 | 250,416 | 240,252 | 5 |
| Leona | 386,784 | 399,136 | 248,812 | 73 |
| Ralf | 389,072 | 343,972 | 246,492 | 47 |
| Clark | 389,556 | 301,584 | 240,780 | 30 |
| Athena | 380,832 | 329,492 | 250,280 | 38 |
| Kensou | 383,832 | 311,316 | 251,308 | 30 |
| Chin | 378,124 | 301,044 | 251,376 | 24 |
| Kasumi | 353,568 | 263,840 | 215,512 | 23 |
| Mai | 389,092 | 449,400 | 267,772 | 89 |
| King | 330,920 | 197,192 | 190,520 | 3 |
| Kim | 373,124 | 284,440 | 234,204 | 24 |
| Chang | 383,144 | 409,964 | 242,148 | 82 |
| Choi | 295,208 | 198,472 | 191,560 | 3 |
| Iori | 389,672 | 407,936 | 250,584 | 77 |
| Mature | 376,852 | 283,856 | 236,040 | 23 |
| Vice | 377,224 | 316,112 | 238,256 | 38 |
| Geese | 386,644 | 301,880 | 227,520 | 36 |
| Krauser | 389,272 | 359,052 | 244,536 | 56 |
| Mr. Big | 389,212 | 378,676 | 245,504 | 65 |
| Chizuru | 389,424 | 328,548 | 248,192 | 39 |
| Goenitz | 365,524 | 314,528 | 230,856 | 41 |
