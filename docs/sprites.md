# Fighter banks and 2 MB placement

[Technical documentation](../README.md#documentation) · [Release 1.0](../CHANGELOG.md)

Applies to both [1.0 disc layouts](../README.md#hashes). Sizes are bytes unless the column specifies sectors. See [patch.md](patch.md#fighter-conversion) for the conversion stages.

## Contents

- [Bank format](#bank-format)
- [Roster](#roster)
- [Allocation rules](#allocation-rules)
- [Relocation algorithm](#relocation-algorithm)
- [Transfer plans](#transfer-plans)
- [Check a layout on the disc](#check-a-layout-on-the-disc)

## Bank format

All offsets below are hexadecimal byte offsets from the start of the restored bank. Multi-byte fields are little-endian. To find sprite number `i`, read its two dimensions first. Skip empty entries. Add the offset stored at `0xA24 + 4*i` to `0x1A24`. Two IDs can lead to exactly the same address.

| Offset | Contents |
| --- | --- |
| `0x0000 + 2*i` | Width and height, one byte each |
| `0x0824` | Four bytes spelling `DSM2` |
| `0x0828` | Offset of the decoder model |
| `0x0A24` | 1,021 slots for 32-bit sprite offsets, ending at 0x1A17 |
| `0x1A18` | `NF96` picture substitution header |
| `0x1A1C` | Absolute offset of the substitution table within the file |
| `0x1A20` | Two 16-bit counts. The second gives the number of eight-byte substitutions for Arcade Frames off. |
| `0x1A24` | Model and base for relative stream offsets |

An `NF96` substitution is an eight-byte record (`<HhhH`). The first halfword selects a picture, the two signed values replace its coordinates and the low 13 bits of the final halfword select the sprite. The remaining bits carry flags. Both the ID and the coordinates must change together.

## Roster

The tables below describe the **1.0 disc**, with hexadecimal fighter IDs and decimal byte counts. For Leona, ID `09` means `PLAYER/P09/F09_HUFF.DAT`. The original and restored columns count entries whose width and height are both nonzero. Several entries can point to one stream. A move may display several sprites at once.

| Fighter | PS1 | Restored | Added | Distinct streams |
| --- | ---: | ---: | ---: | ---: |
| `00` Kyo | 316 | 581 | 265 | 497 |
| `01` Benimaru | 371 | 450 | 79 | 427 |
| `02` Daimon | 231 | 343 | 112 | 342 |
| `03` Terry | 294 | 388 | 94 | 383 |
| `04` Andy | 337 | 433 | 96 | 414 |
| `05` Joe | 298 | 415 | 117 | 389 |
| `06` Ryo | 307 | 386 | 79 | 351 |
| `07` Robert | 325 | 381 | 56 | 362 |
| `08` Yuri | 379 | 421 | 42 | 400 |
| `09` Leona | 359 | 644 | 285 | 624 |
| `0A` Ralf | 545 | 836 | 291 | 790 |
| `0B` Clark | 545 | 767 | 222 | 702 |
| `0C` Athena | 425 | 625 | 200 | 576 |
| `0D` Kensou | 360 | 513 | 153 | 457 |
| `0E` Chin | 343 | 419 | 76 | 417 |
| `0F` Kasumi | 297 | 412 | 115 | 377 |
| `10` Mai | 291 | 518 | 227 | 516 |
| `11` King | 325 | 341 | 16 | 340 |
| `12` Kim | 278 | 351 | 73 | 349 |
| `13` Chang | 201 | 355 | 154 | 353 |
| `14` Choi | 360 | 379 | 19 | 377 |
| `15` Iori | 294 | 531 | 237 | 530 |
| `16` Mature | 320 | 459 | 139 | 438 |
| `17` Vice | 338 | 495 | 157 | 473 |
| `18` Geese | 306 | 414 | 108 | 412 |
| `19` Krauser | 232 | 354 | 122 | 350 |
| `1A` Mr. Big | 237 | 402 | 165 | 388 |
| `1B` Chizuru | 325 | 447 | 122 | 441 |
| `1C` Goenitz | 285 | 426 | 141 | 426 |
| Total | 9,524 | 13,486 | 3,962 | 12,901 |

The difference between 13,486 entries and 12,901 streams is 585 aliases. Counts are local to each bank. For example, Kyo has 581 entries and 497 streams. See [stream reuse](compression.md#stream-reuse) for the deduplication key.

## Allocation rules

The 2 MB loader has a 779,732-byte pool. The two drawing paths use pointers rather than the original fixed bases. Placement depends on the ordered pair of fighters.

| Case | Distinct matchups | Allocation |
| --- | ---: | --- |
| Mirror | 29 | One graphics bank, separate side scripts |
| Standard | 398 | Adjacent banks or ordinary overflow regions |
| Precomputed | 8 | Load and relocate the [ordered pair’s copy](#transfer-plans) |

**Contiguous example, Leona and Yuri.** Leona exceeds the original P1 allocation by 9,272 bytes. P2 starts at the next aligned address after P1. Last addresses in both examples are inclusive.

| Use | First address | Last address | Bytes |
| --- | --- | --- | ---: |
| Leona | `0x800879A4` | `0x800E90C3` | 399,136 |
| Yuri | `0x800E90C4` | `0x801262F3` | 250,416 |
| Free | `0x801262F4` | `0x80145F77` | 130,180 |

**Relocated example, Mai and Chang.** Their banks total 859,364 bytes. Removing 80,008 bytes from Mai’s bank leaves a 369,392-byte head. The transfer includes 108 bytes of alignment and padding.

| Use | First address | Last address | Bytes |
| --- | --- | --- | ---: |
| Mai | `0x800879A4` | `0x800E1C93` | 369,392 |
| Chang | `0x800E1C94` | `0x80145DFF` | 409,964 |
| Free | `0x80145E00` | `0x80145F77` | 376 |

| Space used outside the pool | Bytes including padding |
| --- | ---: |
| Gaps after the game code and common sprites | 19,460 |
| Ends of both action buffers | 25,148 |
| End of Mai’s picture table | 3,216 |
| Ends of both player scripts | 19,096 |
| Victory message buffer | 13,196 |
| Total | 80,116 |

The victory message buffer starts at `0x801EE024`. Loading the 14,542-byte Japanese victory message overwrites this layout’s last 13,196 bytes there. A change of opponent also changes the available script tails. A bank split this way cannot be reused as a contiguous survivor.

## Relocation algorithm

The builder tries the available regions without the victory message buffer first. It sorts complete compressed streams by descending length, rounds each allocation up to four bytes and selects the smallest region with sufficient space. Each block reserves four bytes at its end. A failed placement can be retried with the other fighter.

<details>
<summary>tools/dynamic_banks.py · L57–65</summary>

```python
for length, start in spans:
    size = (length + 3) & ~3
    room = [end - base - len(block) - 4 for (base, end), block in zip(gaps, blocks)]
    candidates = [i for i, r in enumerate(room) if r >= size]
    if not candidates:
        return None
    k = min(candidates, key=room.__getitem__)
    new[start] = gaps[k][0] + len(blocks[k]) - BASE
    blocks[k] += bank[start : start + length].ljust(size, b"\0")
```

</details>

The builder rewrites all 1,021 offsets so aliases still resolve to the same stream. The fallback pointer uses the file base and receives a separate fix.

`tools/dynamic_banks.py` · L67–71

```python
for i, o in enumerate(offsets):
    if 0x1A24 + o in new:
        struct.pack_into("<I", data, 0xA24 + 4 * i, new[0x1A24 + o] - 0x1A24)
if fb in new:
    struct.pack_into("<I", data, 0x1A1C, new[fb])
```

## Transfer plans

Each special copy ends in 21 little-endian words. The console reads the copy into the fighter pool, validates the trailer, copies each block to its destination and loads the second bank after the retained head.

| Word | Meaning |
| --- | --- |
| 0 | Retained length in bytes |
| 1–18 | Up to nine destination address and byte count pairs |
| 19 | Zero |
| 20 | Checksum making the sum of all words zero modulo 2³² |

<details>
<summary>hooks/kof96_hooks.c · L903–919</summary>

```c
const u32 *plan = (const u32 *)(P1_HUFF_ADDR + (v->sectors << 11) - 84);
u32 sum;
do {
    cd_read_retry(v->lba,v->sectors,(void *)P1_HUFF_ADDR);
    sum = 0;
    for (int j = 0; j < 21; j++) sum += plan[j];
} while (sum || plan[19] || (plan[0] & 3u) || !plan[0]);
u32 head = *plan++, next = P1_HUFF_ADDR + head;
const u8 *src = (const u8 *)next;
for (; plan[0]; plan += 2) {
    cache_invalidate_range(plan[0],plan[0]+plan[1]);
    fn_memcpy((void *)plan[0],src,plan[1]);
    src+=plan[1];
}
int slot = v->slot;
u32 other = slot ? id1 : id2, size = slot ? full1 : full2;
load_huff_raw(other,next,size);
```

</details>

The builder intersects the free ranges for both player orders. If the same split bank fits in that intersection, both orders can use one LBA. Otherwise the builder stores separate copies. Five shared pairs and three order-specific pairs occupy 2,382 sectors.

**LBA** counts raw sectors from zero. **Head** gives the bytes of the split bank left at the start of the pool. **Moved** includes alignment and the padding at the end of each copied block. **Free** is the remainder of the 779,732-byte fighter pool after both banks are in position.

| P1 vs. P2 | Split bank | LBA | Sectors | Head | Moved | Free |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| Kyo × Mai | Mai | 16933 | 220 | 402,056 | 47,428 | 68 |
| Mai × Kyo | Mai | 16933 | 220 | 402,056 | 47,428 | 68 |
| Leona × Mai | Mai | 16713 | 220 | 380,568 | 68,928 | 28 |
| Mai × Leona | Mai | 16292 | 220 | 380,568 | 68,928 | 28 |
| Leona × Chang | Chang | 16512 | 201 | 379,556 | 30,448 | 1,040 |
| Chang × Leona | Chang | 16512 | 201 | 379,556 | 30,448 | 1,040 |
| Mai × Chang | Mai | 16072 | 220 | 369,392 | 80,116 | 376 |
| Chang × Mai | Mai | 15192 | 220 | 369,392 | 80,116 | 376 |
| Mai × Iori | Mai | 15852 | 220 | 371,104 | 78,404 | 692 |
| Iori × Mai | Mai | 14771 | 220 | 371,104 | 78,404 | 692 |
| Mai × Krauser | Mai | 15632 | 220 | 420,592 | 28,864 | 88 |
| Krauser × Mai | Mai | 15632 | 220 | 420,592 | 28,864 | 88 |
| Mai × Mr. Big | Mai | 15412 | 220 | 400,960 | 48,520 | 96 |
| Mr. Big × Mai | Mai | 15412 | 220 | 400,960 | 48,520 | 96 |
| Chang × Iori | Chang | 14991 | 201 | 370,864 | 39,148 | 932 |
| Iori × Chang | Chang | 14991 | 201 | 370,864 | 39,148 | 932 |

## Check a layout on the disc

This Python 3 example opens a verified 1.0 raw BIN read-only. Either the merged BIN or Track 01 works. Save it as `layout.py` and run `python layout.py "path to your.bin"`. It reads only the 220 sectors for Mai on the left against Chang.

```python
import struct
import sys

with open(sys.argv[1], "rb") as disc:
    disc.seek(16072 * 2352)
    raw = disc.read(220 * 2352)
if len(raw) != 220 * 2352:
    raise ValueError("Short read")
data = b"".join(raw[i + 24:i + 2072] for i in range(0, len(raw), 2352))
plan = struct.unpack_from("<21I", data, len(data) - 84)
if sum(plan) & 0xFFFFFFFF or plan[19] or plan[0] != 369392:
    raise ValueError("Unexpected 1.0 transfer plan")
moved = 0
for address, size in zip(plan[1:19:2], plan[2:19:2]):
    if not address:
        break
    print(f"0x{address:08X}  {size}")
    moved += size
print(plan[0], moved, 779732 - plan[0] - 409964)
```

The last line should read `369392 80116 376`. The line starting with `0x801EE024` accounts for 13,196 bytes in the victory text buffer.
