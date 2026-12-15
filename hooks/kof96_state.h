/* Fixed-address hook state & 8 MB 3-Zone RAM layout, shared by kof96_hooks.c,
 * kof96_inflate_wrap.c, kof96_cdda_loop.c, and kof96_ext8.c (single source of truth).
 *
 * 2 MB hook state lives in user RAM 0x801FC400..0x801FDCC0, between the resident image
 * + InflateSm (0x801F7A80..0x801FC400) and the deepest measured stack use (0x801FECD0,
 * >= 4 KB margin); zeroed by kof96_boot_finish.
 *
 * NOT at 0x8004F2D8..0x800502B0: that is libetc's interrupt stack (set up at 0x80042BD0,
 * sp = 0x800502B0). State kept there was overwritten by nested interrupt frames, and
 * hook writes there corrupted live interrupt frames -> random crashes on real hardware.
 */
#ifndef KOF96_STATE_H
#define KOF96_STATE_H

#include <stdint.h>

#define STATE_BASE   0x801FC400u
#define STATE_END    0x801FDCC0u

#define ST_CACHE     (STATE_BASE + 0x000u)   /* struct cache_entry[28], 448 B */
#define ST_PARA_BAK  (STATE_BASE + 0x1C0u)   /* u8[2][832], 1664 B */
#define ST_SCALARS   (STATE_BASE + 0x840u)   /* 0x80 B of scalars below */
#define ST_PAL_BAK   (STATE_BASE + 0x8C0u)   /* u8[2][2048], 4096 B */

#define ST_(off)     (ST_SCALARS + (off))
#define ST_DBG_HAS_8MB    ST_(0x00)
#define ST_DBG_MISS_DST   ST_(0x04)
#define ST_DBG_MISS_LBA   ST_(0x08)
#define ST_DBG_ZK96       ST_(0x0C)
#define ST_PROBE_WORD     ST_(0x10)
#define ST_SAVED_LBA      ST_(0x14)
#define ST_SAVED_TRACK    ST_(0x18)
#define ST_LAST_STAGE_P2  ST_(0x19)
#define ST_STAGE_P2_VALID ST_(0x1A)
#define ST_LOOP_TICK      ST_(0x1C)
#define ST_PAL_LBA        ST_(0x24)   /* u32[2] */
#define ST_PAL_NEXT       ST_(0x2C)
#define ST_PARA_LBA       ST_(0x30)   /* u32[2] */
#define ST_PARA_SIZE      ST_(0x38)   /* u32[2] */
#define ST_VAB_SCRATCH    ST_(0x40)
#define ST_SLOT_BASE      ST_(0x44)   /* u32[2] */
#define ST_SLOT_END       ST_(0x4C)   /* u32[2] */
#define ST_SLOT_FULL      ST_(0x54)   /* u8[2] */
#define ST_PIC_PATCHED    ST_(0x56)   /* u8[2] */
#define ST_PIC_PATH       ST_(0x58)   /* char *[2] */
#define ST_STG_BUF        ST_(0x60)   /* u32: 2 MB R2+ staging RAM ptr (0 = inactive) */
#define ST_STG_LBA        ST_(0x64)   /* u32: staged span start LBA */
#define ST_STG_END        ST_(0x68)   /* u32: staged span exclusive end LBA */
#define ST_STG_VAB_HI     ST_(0x6C)   /* u32: RAM ptr where non-VAB files begin */
#define ST_STG_LO         ST_(0x70)   /* u32: bottom of free HUFF half (VAB unpack scratch) */
#define ST_BAR_VSYNC      ST_(0x74)   /* u32: last loading_bar_pump VSync tick */
#define ST_BAR_DIV        ST_(0x78)   /* u8: loading bar divider */
#define ST_PRELOAD_STATE  ST_(0x79)   /* u8: 8 MB preload state (0=menu, 1=R1, 2=match) */
#define ST_SLOT_VID       ST_(0x7C)   /* u8[2]: HUFF ID per 2 MB slot */
#define ST_SLOT_SPILL     ST_(0x7E)   /* u8[2]: bitmask of k_spills[0..4] owned by each 2 MB slot */

/* 8-byte descriptor { stow_src_va, byte_len } for Zone C2 in dead orig_cd_read_file body */
#define EXT8_STOW_DESC_VA 0x8001B1D8u

/* 8 MB Extended RAM 3-Zone layout (0x80200000..0x80800000 = 6,144 KB; single source of truth!)
 *   Zone A  : 0x80200000 .. zone_b_base  (~1,380 KB) Permanent contiguous boot preload (NEVER evicted)
 *   Zone B  : zone_b_base .. 0x807F8000  (~4,730 KB) Unified dynamic match + elastic stage arena
 *   Zone C1 : 0x807F8000 .. 0x807FA000   (    8 KB) ext_ram_meta (Zone A state + 384 Zone B entries)
 *   Zone C2 : 0x807FA000 .. 0x807FE000   (   16 KB) 8 MB-only upper-RAM code + Zone A descriptor table
 */
#define ZONE_A_BASE       0x80200000u
#define ZONE_B_END        0x807F8000u
#define EXT_META_BASE     0x807F8000u
#define EXT_META_SIZE     0x00002000u  /* 8 KB */
#define EXT_CODE_BASE     0x807FA000u
#define EXT_CODE_END      0x807FE000u
#define EXT_CODE_SIZE     (EXT_CODE_END - EXT_CODE_BASE) /* 16 KB */

#define ZA_MAGIC          0x4B393641u  /* "K96A" */
#define ZB_MAGIC          0x4B393642u  /* "K96B" */
#define ZB_KEY_HUFF       0x80000000u
#define ZB_MAX            384u
#define ZA_MAX            256u

struct za_hdr {
    uint32_t start_lba;
    uint32_t n_sectors;
    uint32_t count;
    uint32_t ram_bytes;
    uint32_t zone_b_base;
    uint32_t fingerprint;
};

struct za_ent {
    uint32_t lba;
    uint32_t size;
    uint32_t ram_off;
};

struct zb_entry {
    uint32_t key;    /* lba (< 0x80000000) or (ZB_KEY_HUFF | vid) for fighter HUFF */
    uint32_t ptr;    /* 4-byte aligned VA in [zone_b_base, ZONE_B_END) */
    uint32_t size;   /* stored byte length (K96Z compressed or raw bytes); 0 = dead */
    uint32_t tag;    /* fighter bitmask (bits 0..28=cid, 0=stage/other) */
    uint32_t lru;    /* monotonic LRU tick */
};

struct ext_ram_meta {
    uint32_t za_magic;         /* +0x00: ZA_MAGIC once Zone A preload + compact succeeded */
    uint32_t za_fp;            /* +0x04: build fingerprint */
    uint32_t za_bytes;         /* +0x08: compacted Zone A byte size */
    uint32_t zone_b_base;      /* +0x0C: 16-byte aligned start of Zone B */
    uint32_t za_head_word;     /* +0x10: first word of Zone A RAM (soft-reset integrity check) */
    uint32_t za_tail_word;     /* +0x14: last word of Zone A RAM (soft-reset integrity check) */
    uint32_t zb_magic;         /* +0x18: ZB_MAGIC once Zone B initialized */
    uint32_t zb_ptr;           /* +0x1C: bump write pointer in Zone B */
    uint32_t zb_cnt;           /* +0x20: number of entries in zb[] */
    uint32_t lru_tick;         /* +0x24: monotonic LRU tick */
    uint32_t cur_tag;          /* +0x28: tag for next file_put */
    uint32_t team_pin_mask;    /* +0x2C: active match pin mask (6 team fighters + alt bits) */
    uint32_t za_hits;          /* +0x30: Zone A cache hits */
    uint32_t zb_hits;          /* +0x34: Zone B cache hits */
    uint32_t zb_misses;        /* +0x38: CD misses (files + HUFFs) */
    uint32_t zb_evicts;        /* +0x3C: Zone B evictions */
    uint32_t zb_compacts;      /* +0x40: Zone B compactions */
    uint32_t za_preloaded;     /* +0x44: 0=pending, 1=cold preloaded, 2=soft-reset reused, 3=skipped */
    uint32_t cd_reads_match;   /* +0x48: CD reads performed while in match */
    uint32_t pad4c;            /* +0x4C */
    struct zb_entry zb[ZB_MAX];/* +0x50: 384 * 20 = 7,680 B -> total 7,760 B <= 8,192 B */
};

#define g_ext ((struct ext_ram_meta *)EXT_META_BASE)

/* Dispatch table pinned at EXT_CODE_BASE (0x807FA000) in Zone C2.
 * Called ONLY by 2 MB resident K0 when g_has_8mb == 1. */
struct ext8_api {
    void (*init)(void);
    void (*boot_preload)(void);
    int  (*file_get)(uint32_t lba, void *dst, uint32_t *out_raw_size);
    void (*file_put)(uint32_t lba, const void *src, uint32_t size);
    void (*load_huff_pair)(uint8_t id1, uint8_t id2, uint32_t *out_p1, uint32_t *out_p2);
    void (*on_load_state)(int32_t load_st, uint8_t round_num, uint8_t game_mode);
};

#define EXT8 ((const struct ext8_api *)EXT_CODE_BASE)

#endif
