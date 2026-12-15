# DSM2 sprite codec

[Technical documentation](../README.md#documentation) · [Release 1.0](../CHANGELOG.md)

KOF ’96 uses a byte-oriented context model and Huffman codes for active fighter pixels. The [bank header](sprites.md#bank-format) identifies the decoder. The [file loader](loading.md#stage-files-and-overlays) handles K96Z independently.

## Contents

- [Decoder dispatch](#decoder-dispatch)
- [Scratchpad layout](#scratchpad-layout)
- [Context and symbols](#context-and-symbols)
- [Stream reuse](#stream-reuse)

## Decoder dispatch

The hook at `0x8003B484` checks for the four bytes `DSM2`. As a little-endian word they read `0x324D5344`. If the signature is absent, execution continues in SNK’s Huffman decoder at `0x8003B48C`. This keeps the original decoder available for shared graphics and the waiting teammates.

| Model offset | Layout |
| --- | --- |
| `+0x00` | `DSM2` signature |
| `+0x08` | 16-bit offset to secondary tables |
| `+0x0A` | 16-bit primary table count K |
| `+0x0C` | 256-byte context map |
| `+0x10C` | K primary tables of 128 little-endian halfwords each |

## Scratchpad layout

The R3000A scratchpad has two 512-byte slots. The first starts at `0x1F800000` and the second at `0x1F800200`. Table entries stay in main RAM.

| Offset in slot | Bytes | Contents |
| --- | ---: | --- |
| `0x000` | 4 | Signature |
| `0x004` | 4 | Pointer to the model in main RAM |
| `0x010` | 240 | Row buffer for the copy and context operations |
| `0x100` | 256 | Context to Huffman table map |

The row buffer starts filled with `0xFF`. Each decoded byte replaces the previous row’s byte at the same column, after the decoder has used it for prediction. A 16-pixel row consumes eight bytes.

## Context and symbols

DSM1 uses four bits from the preceding byte and eight from the row above. Its context map has 4,096 entries. KOF ’96 DSM2 selects the upper nibble from each neighbor, reducing the map to 256 entries.

For previous byte `P` and upper byte `U`, the index is `(P & 0xF0) | (U >> 4)`. The map yields the table number. The next seven bits select a 16-bit entry. Long codes use a second lookup, up to 11 bits in total.

`tools/kof96_codecs.py` · L591–594

```python
U = np.int64(dst[o - W]) if o >= W else np.int64(255)
t = np.int64(model[_DSM2_O_MAP + (ph | (U >> 4))])
a = _DSM2_O_LUT + (t << 8) + ((buf >> 24) & 0xFE)
e = np.int64(model[a]) | (np.int64(model[a + 1]) << 8)
```

<details>
<summary>hooks/kof96_sprdec.S · L90–101</summary>

```text
.Ldsm_sym:
        lbu     $v0, 0($t2)
.Ldsm_sym1:
        srl     $t8, $t0, 24
        srl     $v0, $v0, 4
        or      $v0, $v0, $t3
        lbu     $t7, 0($v0)
        andi    $t8, $t8, 0xfe
        sll     $v0, $t7, 8
        addu    $v0, $v0, $t8
        addu    $v0, $v0, $a3
        lh      $v0, 0($v0)
```

</details>

| Entry | Interpretation |
| --- | --- |
| Literal | Byte value in bits 4–11 |
| Run | Length minus one in bits 4–11, with the source encoded separately |
| Escape | Literal supplied in the stream |
| Secondary table | Lookup using the remaining code bits |

Each packed byte holds two four-bit palette indices. This 16-pixel row can be encoded as a four-byte copy from above, literal `AA`, then three repetitions of that byte. The encoder chooses the representation by bit cost.

| Row | First eight pixels | Last eight pixels |
| --- | --- | --- |
| Above | `12 34 56 78` | `91 82 73 64` |
| Current | `12 34 56 78` | `AA AA AA AA` |

## Stream reuse

The encoder interns streams using width, height and encoded bytes as the key. Identical keys share an offset. Each sprite keeps its original index. All aliases must be updated together during [relocation](sprites.md#relocation-algorithm).

<details>
<summary>tools/restore_frames.py · L798–808</summary>

```python
streams: dict[tuple[int, int, bytes], int] = {}

def emit(si: int) -> None:
    key = keys[si]
    w, h, payload = key
    buf[si * 2] = w
    buf[si * 2 + 1] = h
    if key not in streams:
        streams[key] = len(buf) - 0x1A24
        buf.extend(payload)
    offsets[si] = streams[key]
```

</details>
