/* Resident disc loader and fighter bank manager for SLPS-00834.
 * The 2 MB layout uses a shared pool and spill regions for large pairs.
 * The 8 MB path delegates team caching to kof96_ext8.c.
 */
#include <stdint.h>
#include "psx_ram8.h"

typedef uint8_t  u8;
typedef uint16_t u16;
typedef uint32_t u32;
typedef int16_t  s16;
typedef int32_t  s32;

extern void psx_flush_cache(void);
extern int  orig_huff_decode(u8 *dst, const u16 *wh, const u16 *lut, const u8 *src);
extern int  k96_inflate_mem(u8 *dst, const u8 *src);
extern u32  k96_unpack_k96z(u8 *dst);
extern void hook_cdda_stop(void);

#include "kof96_diag.h"
#include "kof96_state.h"

/* --- Game & PSX SDK function addresses (SLPS_008.34, linked via build.py symbols for direct jal) --- */
extern int   fn_CdSearchFile(void *, const char *);
extern int   fn_CdPosToInt(const void *);
extern void *fn_CdIntToPos(int, void *);
extern int   fn_CdControl(int, void *, void *);
extern int   fn_CdControlB(int, void *, void *);
extern int   fn_CdSync(int, void *);
extern void *fn_CdReadyCallback(void *);
extern int   fn_CdRead(int, void *, int);
extern int   fn_CdReadSync(int, void *);
extern u32   fn_strlen(const char *);
extern void *fn_memcpy(void *, const void *, u32);

extern int   fn_VSync(int);
extern void  fn_loading_tick(void);
extern void  fn_loading_bar_step(void);
extern void  fn_spu_cd_init(int, int, int);
extern void  fn_cdda_set_vol(int);
extern void  fn_vab_close(int);
extern void  fn_vab_load_slot(int, void *, u32, int);
extern s16   fn_SsVabOpenHeadSt(void *, int, u32);
extern s16   fn_SsVabTransBody(void *, int);
extern void  fn_SsVabTransComp(int);
extern void  fn_stage_load_orig(int, int);
extern int   fn_LoadImage(void *, const void *);
extern int   fn_DrawSync(int);
extern u32   fn_clut_tint_px(int);

/* --- Game globals --- */
#define TRACK_LBA       ((volatile u32 *)0x8004e350)
#define CDDA_CUR_LOC    ((volatile u8 *)0x800518f0)
#define CDDA_NUM_TRACKS (*(volatile u8 *)0x800518f4)
#define CDDA_CUR_TRACK  (*(volatile u8 *)0x800518f8)
#define CDDA_LOOP_FLAG  (*(volatile u8 *)0x800518fc)
#define CDDA_POS_OFF    (*(volatile u32 *)0x80051900)
#define CDDA_POS_TMP    (*(volatile u32 *)0x80051904)
#define CDDA_ELAPSED    (*(volatile u32 *)0x8005f89c)
#define CDDA_VOL        (*(volatile s16 *)0x80087980)
#define BGM_CUR_ID      (*(volatile s16 *)0x801607c8)
#define ROUND_NUM       (*(volatile u8 *)0x80160280)
#define GAME_MODE       (*(volatile u8 *)0x80087968)
#define LOAD_ST         (*(volatile s32 *)0x80087960)
#define LOAD_BAR        (*(volatile s32 *)0x8017993c)
#define LOAD_STEP       (*(volatile s32 *)0x801b04b8)

#define HUFF_SLOT_ID    ((volatile u8 *)0x8004bac4)
#define HUFF_PATHS      ((char **)0x8004bb40)
#define P1_HUFF_PTR     (*(volatile u32 *)0x8008796c)
#define P2_HUFF_PTR     (*(volatile u32 *)0x80087970)
#define F1D_HUFF_PTR    (*(volatile u32 *)0x8019ade0)

#define VAB_P1_SLOT     (*(volatile s16 *)0x801b04bc)
#define VAB_P2_SLOT     (*(volatile s16 *)0x801b0504)
#define VAB_SLOT_CHAR   ((volatile int8_t *)0x801607cc)
#define VAB_PATHS       ((char **)0x8004d670)

#define P1_HUFF_ADDR    0x800879a4u
#define P2_HUFF_ADDR    0x800e6c8cu
#define F1D_HUFF_ADDR   0x80145f78u
#define HUFF_POOL_SIZE  (F1D_HUFF_ADDR - P1_HUFF_ADDR) /* 779,732 B */
#define TIER1_MAX_SIZE  (P2_HUFF_ADDR - P1_HUFF_ADDR)  /* 389,864 B */

/* Verified-untouched 2 MB combat spill segments (0 bytes touched across Team Play R1->R2):
 *   seg 0 (81.5 KB): 4 BG teammates (ONLY when BG TEAMMATES: OFF, or Single/Survivor mode)
 *   seg 1 (12.3 KB): unused gap past GAME.BIN (0x801F192C) before BGxx.BIN (0x801F4A78)
 *   seg 2 ( 6.8 KB): unused tail past max P1 00xx.ACT (22,282 B @ 0x80166860)
 *   seg 3 ( 6.8 KB): unused tail past max P2 00xx.ACT (22,282 B @ 0x8016DC88)
 *   seg 4 ( 6.8 KB): unused tail past F1D_HUFF.DAT (92,216 B @ 0x80145F78) */
struct spill_seg { u32 lo, hi; };
static const struct spill_seg k_spills[5] = {
    { 0x80182ca8u, 0x80197298u },
    { 0x801f1960u, 0x801f4a78u },
    { 0x8016c180u, 0x8016dc88u },
    { 0x80173580u, 0x801750acu },
    { 0x8015c800u, 0x8015e360u },
};
#define P1_PARA_ADDR    0x80087298u
#define P2_PARA_ADDR    0x800875ccu
#define P1_PIC_ADDR     0x8017befcu
#define P2_PIC_ADDR     0x8017df18u

#define MAGIC_K96Z      0x5A36394Bu  /* "K96Z" */
#define MAGIC_NF96      0x3639464Eu  /* "NF96" fallback trailer at +0x1A18 */
#define MAGIC_DSM2      0x324D5344u  /* "DSM2" scratchpad-map byte-Markov Huffman sprite codec */
#define MAGIC_RNS1      0x31534E52u  /* "RNS1" nibble rANS M=256 sprite codec */

/* 8 MB 3-Zone RAM layout comes from kof96_state.h (single source of truth). */

/* 2-slot backup for 0x8006e0b4 (PAL02/GAMEJ.COL + PAL02/UNION.COL, 2 KB each)
 * in the shared state block (kof96_state.h) -> 0 CD reads on Single Play R1->R2! */
#define PAL_ADDR        0x8006e0b4u
#define g_pal_bak       ((u8 (*)[2048])ST_PAL_BAK)

/* --- Hook state ---
 * 2 MB tables + scalars live in the shared block 0x801FC000..0x801FD900 (kof96_state.h,
 * zeroed by kof96_boot_finish). Never 0x8004F2D8..0x800502B0: libetc's interrupt stack.
 * 8 MB metadata tables live in 8 MB RAM at 0x807FA000 (zeroed by kof96_init).
 */
#define MAX_CACHE 28
struct cache_entry {
    u32 dst;
    u32 end;
    u32 lba;
    u32 size;
};

struct kof96_scalars {
    u32 dbg_has_8mb;        /* 0x00 */
    u32 dbg_miss_dst;       /* 0x04 */
    u32 dbg_miss_lba;       /* 0x08 */
    u32 dbg_zk96;           /* 0x0C */
    u32 probe_word;         /* 0x10 */
    u32 saved_lba;          /* 0x14 */
    u8  saved_track;        /* 0x18 */
    u8  last_stage_p2;      /* 0x19 */
    u8  stage_p2_valid;     /* 0x1A */
    u8  pad1b;              /* 0x1B */
    u32 loop_tick;          /* 0x1C */
    u32 pad20;              /* 0x20 */
    u32 pal_lba[2];         /* 0x24 */
    u8  pal_next;           /* 0x2C */
    u8  pad2d[3];           /* 0x2D */
    u32 para_lba[2];        /* 0x30 */
    u32 para_size[2];       /* 0x38 */
    u32 vab_scratch;        /* 0x40 */
    u32 slot_base[2];       /* 0x44 */
    u32 slot_end[2];        /* 0x4C */
    u8  slot_full[2];       /* 0x54 */
    u8  pic_patched[2];     /* 0x56 */
    char *pic_path[2];      /* 0x58 */
    u32 stg_buf;            /* 0x60 */
    u32 stg_lba;            /* 0x64 */
    u32 stg_end;            /* 0x68 */
    u32 stg_vab_hi;         /* 0x6C */
    u32 stg_lo;             /* 0x70 */
    u32 bar_vsync;          /* 0x74 */
    u8  bar_div;            /* 0x78 */
    u8  preload_state;      /* 0x79 */
    u8  pad7a[2];           /* 0x7A */
    u8  slot_vid[2];        /* 0x7C */
    u8  slot_spill_mask[2]; /* 0x7E */
};
_Static_assert(__builtin_offsetof(struct kof96_scalars, preload_state) == 0x79, "kof96_scalars layout mismatch");
_Static_assert(__builtin_offsetof(struct kof96_scalars, slot_vid) == 0x7C, "slot_vid offset mismatch");
_Static_assert(__builtin_offsetof(struct kof96_scalars, slot_spill_mask) == 0x7E, "slot_spill_mask offset mismatch");

#define g_sc          ((struct kof96_scalars *)ST_SCALARS)
#define g_cache       ((struct cache_entry *)ST_CACHE)            /* 448 B */
#define g_para_bak    ((u8 (*)[832])ST_PARA_BAK)                  /* 1664 B */

#define g_para_lba    (g_sc->para_lba)
#define g_para_size   (g_sc->para_size)
#define g_vab_scratch (g_sc->vab_scratch)
#define g_slot_base   (g_sc->slot_base)
#define g_slot_end    (g_sc->slot_end)
#define g_slot_full   (g_sc->slot_full)
#define g_pic_patched (g_sc->pic_patched)
#define g_pic_path    (g_sc->pic_path)
#define g_slot_vid    (g_sc->slot_vid)

u8         g_has_8mb;
u8         g_arcade_frames_off; /* 0 = ON (restored arcade frames), 1 = OFF (authentic stock PS1) */
u8         g_bg_chars_off;      /* 0 = ON (default, cheering BG teammates), 1 = OFF (frees 81.5 KB for 2MB FULL) */

/* Debug counters visible to test harness (shared state block, kof96_state.h) */
#define g_dbg_has_8mb       (*(volatile u32 *)ST_DBG_HAS_8MB)
#define g_dbg_last_miss_dst (*(volatile u32 *)ST_DBG_MISS_DST)
#define g_dbg_last_miss_lba (*(volatile u32 *)ST_DBG_MISS_LBA)
#define g_dbg_zk96_calls    (*(volatile u32 *)ST_DBG_ZK96)
#define g_probe_word        (*(volatile u32 *)ST_PROBE_WORD)

/* --- Boot initialization: shared pepa-tools 2 MB vs 8 MB hardware RAM probe --- */
void kof96_init(void) {
    const volatile u32 *desc = (const volatile u32 *)EXT8_STOW_DESC_VA;
    u32 stow_src = desc[0], stow_len = desc[1];
    if (psx_probe_8mb_default(&g_probe_word)) {
        g_has_8mb = 1;
        g_dbg_has_8mb = 1;
        if (stow_len > 0u && stow_len <= EXT_CODE_SIZE) {
            const u32 *s = (const u32 *)stow_src;
            u32 *d = (u32 *)EXT_CODE_BASE;
            u32 nw = (stow_len + 3u) >> 2;
            while (nw--) *d++ = *s++;
            psx_flush_cache();
            EXT8->init();
        }
    }
    /* Always wipe stowed Zone C2 copy from EXE BSS tail before crt0 runs */
    if (stow_len > 0u) {
        u32 *z = (u32 *)stow_src;
        u32 nw = (stow_len + 3u) >> 2;
        while (nw--) *z++ = 0u;
    }
}

static int is_cacheable_dst(u32 dst) {
    /* Delta-encoded (>> 2) exact 25-entry whitelist (identical set, saves 50 B in K0). */
    static const u16 d[25] = {
        0x0000, 0x0640, 0x40fe, 0x2003, 0x0200, 0x0300, 0x0080, 0x0080,
        0x0000, 0x823a, 0x1d0a, 0x1d09, 0x096e, 0x1226, 0x0807, 0x0807,
        0x06b4, 0x04a9, 0x145f, 0x145f, 0x145f, 0x791e, 0x0018, 0x1615, 0x0018,
    };
    u32 cur = 0x800543b0u;
    for (u32 i = 0; i < 25u; i++) {
        cur = (i == 8u) ? F1D_HUFF_ADDR : (cur + ((u32)d[i] << 2));
        if (cur == dst) return 1;
    }
    return 0;
}

/* flags: bits 0..7 = id, bit 8 = full, bits 16..23 = spill_mask */
static __attribute__((noinline)) void set_slot(int s, u32 flags, u32 base, u32 len) {
    struct kof96_scalars *sc = g_sc;
    u8 id = (u8)flags;
    sc->slot_vid[s]        = id;
    HUFF_SLOT_ID[s]        = id;
    sc->slot_base[s]       = base;
    sc->slot_end[s]        = base + len;
    sc->slot_full[s]       = (u8)((flags >> 8) & 1u);
    sc->slot_spill_mask[s] = (u8)(flags >> 16);
}
#define SLOT_F(id, full, spm) ((u32)(id) | ((u32)(full) << 8) | ((u32)(spm) << 16))

static __attribute__((noinline)) void cache_invalidate_range(u32 start, u32 end) {
    struct cache_entry *c = g_cache;
    for (int i = 0; i < MAX_CACHE; i++) {
        if (c[i].dst && c[i].dst < end && c[i].end > start) c[i].dst = 0;
    }
    if (!g_has_8mb) {
        struct kof96_scalars *sc = g_sc;
        for (int s = 0; s < 2; s++) {
            if (sc->slot_vid[s] == 0xff) continue;
            int hit = (sc->slot_base[s] < end && sc->slot_end[s] > start);
            u8 m = sc->slot_spill_mask[s];
            if (m & 0x80) m = 0; /* Not reusable. Keep the live draw ID. */
            for (int k = 0; !hit && m; k++, m >>= 1) {
                if ((m & 1u) && k_spills[k].lo < end && k_spills[k].hi > start) hit = 1;
            }
            if (hit) {
                sc->slot_vid[s]        = 0xff;
                sc->slot_spill_mask[s] = 0;
                HUFF_SLOT_ID[s]        = 0xff;
            }
        }
        u32 sb = sc->stg_buf;
        if (sb) {
            u32 stg_end_va = sb + ((sc->stg_end - sc->stg_lba) << 11);
            if (start < stg_end_va && end > sb) {
                if (sc->stg_vab_hi > sb && end <= sc->stg_vab_hi) {
                    sc->stg_lba += (sc->stg_vab_hi - sb) >> 11;
                    sc->stg_buf  = sc->stg_vab_hi;
                } else {
                    sc->stg_buf = 0;
                }
            }
        }
    }
}

static int cache_has(u32 dst, u32 lba, u32 size) {
    struct cache_entry *c = g_cache;
    for (int i = 0; i < MAX_CACHE; i++, c++) {
        if (c->dst == dst && c->lba == lba && c->size == size) return 1;
    }
    return 0;
}

static __attribute__((noinline)) void cache_put(u32 dst, u32 lba, u32 size, u32 span) {
    struct cache_entry *c = g_cache;
    int slot = -1;
    for (int i = 0; i < MAX_CACHE; i++) {
        if (c[i].dst == dst) { slot = i; break; }
        if (slot < 0 && c[i].dst == 0) slot = i;
    }
    struct cache_entry *e = &c[slot < 0 ? 0 : slot];
    e->dst  = dst;
    e->end  = dst + span;
    e->lba  = lba;
    e->size = size;
}

u32 __attribute__((noinline)) serve_from_buf(u32 dst, const u8 *src, u32 sz) {
    if (sz >= 16u && *(const u32 *)src == MAGIC_K96Z) {
        u32 raw_sz = *(const u32 *)(src + 4);
        cache_invalidate_range(dst, dst + raw_sz);
        k96_inflate_mem((u8 *)dst, src + 16);
        return raw_sz;
    }
    cache_invalidate_range(dst, dst + sz);
    fn_memcpy((void *)dst, src, sz);
    return sz;
}

/* --- Low-level CD path resolver & exact sector reader --- */
u32 resolve_path(char *path, u8 loc[4], u32 *out_size) {
    u32 size;
    if ((u8)path[0] == 0) {
        fn_memcpy(loc, path + 1, 4);
        fn_memcpy(&size, path + 5, 4);
    } else {
        u8 fp[24];
        hook_cdda_stop();
        BC(0x02, path);
        while (!fn_CdSearchFile(fp, path)) {}
        fn_memcpy(loc, fp, 4);
        size = *(u32 *)(fp + 4);
        if (fn_strlen(path) >= 8) {
            path[0] = 0;
            fn_memcpy(path + 1, fp, 8);
        }
    }
    *out_size = size;
    return (u32)fn_CdPosToInt(loc);
}

/* Draw active loading screen & smoothly advance progress bar at 15 Hz (every 4th VSync)
 * using non-blocking VSync(-1), strictly outside live CdRead DMA3! */
void __attribute__((noinline)) loading_bar_pump(void) {
    s32 st = LOAD_ST, bar = LOAD_BAR;
    if (st < 0 || bar >= 0x91) return;
    struct kof96_scalars *sc = g_sc;
    u32 now = (u32)fn_VSync(-1);
    if (bar != 0 && (u32)(now - sc->bar_vsync) < 4u) return;
    sc->bar_vsync = now;
    u8 period = (g_has_8mb && st == 3 && ROUND_NUM == 0 && (GAME_MODE & 1u)) ? 2u : 1u;
    LOAD_STEP = 0;
    fn_loading_bar_step();
    if (bar == 0 || ++sc->bar_div >= period) {
        sc->bar_div = 0;
        LOAD_BAR = bar + 1;
    }
}

int __attribute__((noinline)) cd_read_run(const u8 loc[4], u32 nsec, void *dst) {
    int res;
    /* Match stock KOF '96 on ALL hardware (2 MB PS1/PSIO & 8 MB MiSTer):
     * NEVER run VSync(0) / GPU DMA2 DrawOTag inside live CdReadSync DMA3! */
    BC(0x20, nsec);
    while (!fn_CdControl(2 /* CdlSetloc */, (void *)loc, 0)) {}
    BC(0x21, dst);
    while (!fn_CdRead((int)nsec, dst, 0x80)) {}
    do {
        res = fn_CdReadSync(1, 0);
        BC(0x22, res);
    } while (res > 0);
    BC(0x23, res);
    return res;
}

static void __attribute__((noinline)) cd_read_retry(u32 lba, u32 nsec, void *dst) {
    u8 loc[4];
    fn_CdIntToPos((int)lba, loc);
    while (cd_read_run(loc, nsec, dst) != 0) {}
}

static void __attribute__((noinline)) cd_read_strict(u32 lba, void *dst_ptr, u32 size) {
    u32 n_full = size >> 11, rem = size & 0x7ffu;
    if (n_full) cd_read_retry(lba, n_full, dst_ptr);
    if (rem) {
        u32 sec_buf[512];
        cd_read_retry(lba + n_full, 1, sec_buf);
        fn_memcpy((u8 *)dst_ptr + (n_full << 11), sec_buf, rem);
    }
}

void cd_read_sectors_exact(const u8 loc[4], u32 lba, void *dst_ptr, u32 size) {
    u32 n_full = size >> 11;
    u32 rem    = size & 0x7ffu;
    u32 dst = (u32)dst_ptr;

    /* One CdRead for all n_full + 1 sectors when the partial tail's overrun (< 2 KB past
     * dst + size) lands in plain load-buffer RAM: save those bytes, read, put them back.
     * A second CdRead for the tail costs a full seek + spin-up per file on real drives /
     * PSIO (~3 s more before the Member Select music). Never overrun into the sound/BSS
     * area below P1_HUFF_ADDR, LOAD_BAR (0x8017993C), SLPS_008.34 live IRQ BSS
     * (0x801A8000..0x801B0594), GAMES.BIN overlay code at 0x801BB6F8, or anything at or
     * above RESIDENT_LO (0x801F7B00, hook code/state + stack). */
    if (rem != 0 && dst >= P1_HUFF_ADDR) {
        u32 over_lo = dst + size, over_hi = dst + ((n_full + 1u) << 11);
        if (over_hi <= 0x801F7B00u &&
            !(over_lo <= 0x8017993Cu && over_hi > 0x8017993Cu) &&
            !(over_lo <  0x801B0594u && over_hi > 0x801A8000u) &&
            !(over_lo <= 0x801BB6F8u && over_hi > 0x801BB6F8u)) {
            u32 sec_buf[512];
            u32 pad = 2048u - rem;
            fn_memcpy(sec_buf, (void *)over_lo, pad);
            cd_read_retry(lba, n_full + 1u, dst_ptr);
            fn_memcpy((void *)over_lo, sec_buf, pad);
            return;
        }
    }
    cd_read_strict(lba, dst_ptr, size);
}

static int __attribute__((noinline)) find_slot(u8 id) {
    /* Pair-specific offsets expire when either player changes. The
     * victory message may also reuse the bank after the last KO. */
    for (int i=0;i<2;i++)
        if (g_slot_vid[i]==id && !(g_sc->slot_spill_mask[i]&0x80)) return i;
    return -1;
}

u32 __attribute__((noinline)) resolve_huff_info(u8 id, u8 loc[4], u32 *out_size) {
    static const u32 stock_bytes[] = {
#include "stock_sizes.h"
    };
    u32 lba = resolve_path(HUFF_PATHS[id], loc, out_size);
    if (g_arcade_frames_off && id && id < sizeof stock_bytes / sizeof *stock_bytes)
        *out_size = stock_bytes[id];
    return lba;
}

static int __attribute__((noinline)) bg_is_free(void) {
    u8 gm = GAME_MODE;
    return g_bg_chars_off || !(gm & 1u) || gm == 5u;
}

/* 2 MB Team Play R2+ 1-shot contiguous incoming-fighter small-file + VAB staging:
 * tools/build.py lays out every PLAYER/Pxx/ folder contiguously as:
 *   *.VAB -> small files -> SQxx.PRG -> Fxx_HUFF.DAT.
 * Reads [VAB..SQ] in ONE contiguous CdRead at the top of the vacated HUFF half so VAB
 * unpacks cleanly at free_lo without overlapping the remaining small files. */
static __attribute__((noinline)) void stage_incoming_2mb(void) {
    u16 p1_cid = *(volatile u16 *)0x8005ef8au;
    u16 p2_cid = *(volatile u16 *)0x8005f16au;
    if (p1_cid >= 29u || p2_cid >= 29u) return;

    u8 id1 = (u8)(p1_cid + 1u);
    u8 id2 = (u8)(p2_cid + 1u);
    if (id1 == id2) return;
    /* A second overlay request can arrive after both banks are live.
     * A split bank occupies RAM even though find_slot excludes it from reuse. */
    if (g_slot_vid[0] == id1 && g_slot_vid[1] == id2) return;

    int s1 = find_slot(id1);
    int s2 = find_slot(id2);
    if ((s1 >= 0) == (s2 >= 0)) return;

    int keep_s    = (s1 >= 0) ? s1 : s2;
    u32 in_cid    = (s1 >= 0) ? p2_cid : p1_cid;
    u8  in_vid    = (s1 >= 0) ? id2 : id1;
    int in_player = (s1 >= 0) ? 1 : 0;

    struct kof96_scalars *sc = g_sc;
    u8 loc[4];
    u32 free_lo, free_hi;
    if (sc->slot_base[keep_s] == P1_HUFF_ADDR) {
        u32 cur_end = (sc->slot_end[keep_s] + 3u) & ~3u;
        if (cur_end > P2_HUFF_ADDR) {
            u32 in_full = 0;
            resolve_huff_info(in_vid, loc, &in_full);
            u32 klen = cur_end - P1_HUFF_ADDR;
            if (klen + ((in_full + 3u) & ~3u) > HUFF_POOL_SIZE + (bg_is_free() ? 116000u : 32000u)) {
                cur_end = P2_HUFF_ADDR;
                sc->slot_end[keep_s]  = cur_end;
                sc->slot_full[keep_s] = 0;
            }
        }
        free_lo = cur_end;
        free_hi = F1D_HUFF_ADDR;
    } else {
        free_lo = P1_HUFF_ADDR;
        free_hi = sc->slot_base[keep_s];
    }

    u32 vab_sz, sq_sz, para_sz;
    u32 min_lba  = resolve_path(VAB_PATHS[in_cid], loc, &vab_sz);
    u32 vab_end  = min_lba + ((vab_sz + 2047u) >> 11);
    u32 sq_lba   = resolve_path(((char **)0x8004c5e8u)[in_cid], loc, &sq_sz);
    u32 max_end  = sq_lba + ((sq_sz + 2047u) >> 11);
    u32 para_lba = resolve_path(((char **)(in_player ? 0x8004c51cu : 0x8004c4a8u))[in_cid], loc, &para_sz);

    if (free_hi <= free_lo || max_end <= min_lba) return;
    u32 span_nsec  = max_end - min_lba;
    u32 span_bytes = span_nsec << 11;
    if (span_bytes > (free_hi - free_lo)) return;

    u32 stage_buf    = free_hi - span_bytes;
    u32 stage_vab_hi = stage_buf + ((vab_end - min_lba) << 11);
    if (free_lo + 0x28000u > stage_vab_hi) return;

    fn_loading_tick();
    hook_cdda_stop();
    cd_read_retry(min_lba, span_nsec, (void *)stage_buf);
    loading_bar_pump();

    sc->stg_buf    = stage_buf;
    sc->stg_lba    = min_lba;
    sc->stg_end    = max_end;
    sc->stg_vab_hi = stage_vab_hi;
    sc->stg_lo     = free_lo;

    if (para_sz <= 832u && para_lba >= min_lba && para_lba < max_end) {
        const u8 *psrc = (const u8 *)stage_buf + ((para_lba - min_lba) << 11);
        if (para_sz < 16u || *(const u32 *)psrc != MAGIC_K96Z) {
            sc->para_lba[in_player]  = para_lba;
            sc->para_size[in_player] = para_sz;
            fn_memcpy(g_para_bak[in_player], psrc, para_sz);
        }
    }
}

/* --- Hook 3: cd_read_file (replaces 0x8001b1d0) --- */
void hook_cd_read_file(char *path, void *dst_ptr) {
    u8 loc[4];
    u32 size, lba, dst = (u32)dst_ptr;
    struct kof96_scalars *sc = g_sc;

    if (!path) return;
#ifdef KOF96_DIAG
    diag_install();
#endif
    BC(0x01, path);
    sc->dbg_has_8mb = g_has_8mb;

    /* 8 MB mode: 1-shot boot preload into Zone A + Zone B Team Play preloader (Zone C2) */
    if (g_has_8mb) {
        EXT8->boot_preload();
        EXT8->on_load_state(LOAD_ST, ROUND_NUM, GAME_MODE);
    } else if (ROUND_NUM == 0) {
        sc->stg_buf = 0;
    } else if ((GAME_MODE & 1u) && dst == 0x801a3228u && sc->stg_buf == 0 && (u32)path >= 0x801bb6f8u) {
        stage_incoming_2mb();
    }

    lba = resolve_path(path, loc, &size);

    int pic_i = (dst == P1_PIC_ADDR) ? 0 : ((dst == P2_PIC_ADDR) ? 1 : -1);
    if (pic_i >= 0) {
        sc->pic_path[pic_i] = path;
    }

    /* Fast path 1: P1/P2 PARA.BIN pristine backup */
    int pslot = (dst == P1_PARA_ADDR) ? 0 : ((dst == P2_PARA_ADDR) ? 1 : -1);
#ifdef KOF96_DIAG
    /* The second diagnostic code span occupies ST_PAL_BAK. */
    int is_pal = 0;
#else
    int is_pal = (dst == PAL_ADDR);
#endif
    if (pslot >= 0 && size <= 832) {
        if (sc->para_lba[pslot] == lba && sc->para_size[pslot] == size) {
            fn_memcpy(dst_ptr, g_para_bak[pslot], size);
            return;
        }
    }

    /* Fast path 1b: 2-slot PAL02/GAMEJ.COL + PAL02/UNION.COL backup (0 CD reads on Single Play R2!) */
    if (is_pal && size == 2048u) {
        for (int s = 0; s < 2; s++) {
            if (sc->pal_lba[s] == lba) {
                fn_memcpy(dst_ptr, g_pal_bak[s], 2048u);
                cache_put(dst, lba, size, 2048u);
                return;
            }
        }
    }

    /* Fast path 2: Read-only 2 MB RAM buffer cache hit */
    int cacheable = is_cacheable_dst(dst);
    if (cacheable && cache_has(dst, lba, size)) return;

    u32 final_size = size;
    int from_ext = 0;
    if (g_has_8mb) {
        from_ext = EXT8->file_get(lba, dst_ptr, &final_size);
    } else {
        u32 sb = sc->stg_buf;
        if (sb && lba >= sc->stg_lba && lba + ((size + 2047u) >> 11) <= sc->stg_end) {
            const u8 *src = (const u8 *)sb + ((lba - sc->stg_lba) << 11);
            u32 out_sz = size, need = 0;
            if (size >= 16u && *(const u32 *)src == MAGIC_K96Z) {
                out_sz = *(const u32 *)(src + 4);
                need = out_sz - *(const u32 *)(src + 8) + 256u;
            }
            if ((u32)src >= dst + out_sz || dst >= (u32)src + size ||
                ((u32)src > dst && ((u32)src - dst) >= need)) {
                final_size = serve_from_buf(dst, src, size);
                from_ext = 1;
            }
        }
    }
    if (!from_ext) {
        fn_loading_tick();
        hook_cdda_stop();
        cache_invalidate_range(dst, dst + size);
        cd_read_sectors_exact(loc, lba, dst_ptr, size);
        loading_bar_pump();

        /* Cache raw/K96Z disc bytes into 8 MB Zone B BEFORE in-place unpack so stages
         * (BG/STBG/STxx_0,1.BIN) and dynamic assets stay 3x-4x smaller in Zone B! */
        if (g_has_8mb && dst < 0x80200000u) {
            EXT8->file_put(lba, dst_ptr, size);
        }
        if (size >= 16 && *(const u32 *)dst_ptr == MAGIC_K96Z) {
            BC(0x30, dst);
            u32 raw_sz = *(const u32 *)((const u8 *)dst_ptr + 4);
            cache_invalidate_range(dst, dst + raw_sz);
            final_size = k96_unpack_k96z((u8 *)dst_ptr);
        }
    }

    if (pic_i >= 0) sc->pic_patched[pic_i] = 0;
    if (dst >= 0x801b0000u && dst < 0x80200000u) psx_flush_cache();

    if (pslot >= 0 && final_size <= 832) {
        sc->para_lba[pslot] = lba; sc->para_size[pslot] = final_size;
        fn_memcpy(g_para_bak[pslot], dst_ptr, final_size);
    } else {
        if (is_pal && final_size == 2048u) {
            int s = (sc->pal_lba[0] == lba) ? 0 : ((sc->pal_lba[1] == lba) ? 1 : (int)(sc->pal_next++ & 1));
            sc->pal_lba[s] = lba;
            fn_memcpy(g_pal_bak[s], dst_ptr, 2048u);
        }
        if (cacheable) cache_put(dst, lba, size, final_size);
    }
}

/* Patch PIC entries in P1_PIC/P2_PIC RAM:
 *  - stock_mode == 0: Tier-2 fallbacks only (2 MB heavy+heavy matchups)
 *  - stock_mode == 1: ALL cut-frame stock PS1 fallbacks (EX OPTIONS: ARCADE FRAMES OFF) */
static void apply_tier2_fallback(u32 huff_base, int player_idx, int stock_mode) {
    if (*(const u32 *)(huff_base + 0x1a18u) != MAGIC_NF96) return;
    u32 fb_off = *(const u32 *)(huff_base + 0x1a1cu);
    u32 packed = *(const u32 *)(huff_base + 0x1a20u);
    u32 fb_cnt = stock_mode ? (packed >> 16) : (packed & 0xffffu);
    if (fb_off == 0 || fb_cnt == 0) return;

    u32 pic_base = (player_idx == 0) ? P1_PIC_ADDR : P2_PIC_ADDR;
    const u16 *p = (const u16 *)(huff_base + fb_off);
    for (u32 i = 0; i < fb_cnt; i++, p += 4) {
        u16 *pe = (u16 *)(pic_base + (u32)p[0] * 8u);
        pe[0] = p[1];
        pe[1] = p[2];
        pe[2] = (u16)((pe[2] & 0x2000u) | (p[3] & ~0x2000u));
    }
    g_pic_patched[player_idx] = 1;
}

static void ensure_clean_pic(int player_idx) {
    if (g_pic_patched[player_idx] && g_pic_path[player_idx]) {
        u32 pic_base = (player_idx == 0) ? P1_PIC_ADDR : P2_PIC_ADDR;
        cache_invalidate_range(pic_base, pic_base + 8u);
        hook_cd_read_file(g_pic_path[player_idx], (void *)pic_base);
    }
}

static void __attribute__((noinline)) finish_huff_pair(u32 p1, u32 p2, u8 full1, u8 full2) {
    u32 bases[2] = { p1, p2 };
    u8  fulls[2] = { full1, full2 };
    for (int p = 0; p < 2; p++) {
        if (g_arcade_frames_off) apply_tier2_fallback(bases[p], p, 1);
        else if (!fulls[p])      apply_tier2_fallback(bases[p], p, 0);
        else                     ensure_clean_pic(p);
        u32 sp = 0x1f800000u + (u32)p * 0x200u;
        u32 magic = *(const u32 *)(bases[p] + 0x824u);
        if (magic == MAGIC_DSM2) {
            u32 model = bases[p] + *(const u32 *)(bases[p] + 0x828u);
            *(volatile u32 *)(sp + 0u) = magic;
            *(volatile u32 *)(sp + 4u) = model;
            fn_memcpy((void *)(sp + 0x100u), (const void *)(model + 12u), 256u);
        } else {
            fn_memcpy((void *)sp, (const void *)(bases[p] + 0x824u), 0x200u);
        }
    }
    P1_HUFF_PTR  = p1;
    P2_HUFF_PTR  = p2;
    F1D_HUFF_PTR = F1D_HUFF_ADDR;
}

static void __attribute__((noinline)) load_huff_raw(u8 id, u32 dst, u32 max_bytes) {
    u8 loc[4];
    u32 fsize;
    u32 lba = resolve_huff_info(id, loc, &fsize);
    u32 to_read = (fsize <= max_bytes) ? fsize : max_bytes;
    BC(0x41, id);

    fn_loading_tick();
    hook_cdda_stop();
    cache_invalidate_range(dst, dst + to_read);
    cd_read_sectors_exact(loc, lba, (void *)dst, to_read);
    loading_bar_pump();
}

static u32 apply_reloc(u32 off, const u32 *rlo, const u32 *rdel, int nr) {
    while (nr--) {
        if (off >= rlo[nr]) return off + rdel[nr];
    }
    return off;
}

/* Multi-chunk streaming spill loader for 2 MB fighter banks:
 * Loads head into [head_dst, head_dst + head_avail) and streams overflow sprites into
 * k_spills[start_k..4] (zero overrun past seg_hi!). Patches offs[] and fb_off in-place
 * at load time so KOF '96's native sprite drawer resolves spilled sprites at zero cycle cost. */
static u32 __attribute__((noinline)) load_huff_spilled(u8 id, u32 head_dst, u32 head_avail, int bg_free, u8 *out_mask) {
    u8 loc[4];
    u32 fsize;
    u32 lba = resolve_huff_info(id, loc, &fsize);
    u32 head_sec = head_avail >> 11;
    u32 head_bytes = head_sec << 11;
    if (head_bytes < 0x8000u || head_bytes >= fsize) return 0;

    BC(0x42, id);
    fn_loading_tick();
    hook_cdda_stop();
    cache_invalidate_range(head_dst, head_dst + head_bytes);
    cd_read_retry(lba, head_sec, (void *)head_dst);

    const u16 *wh = (const u16 *)head_dst;
    u32 *offs = (u32 *)(head_dst + 0xA24u);
    u32 fb_off = (*(const u32 *)(head_dst + 0x1A18u) == MAGIC_NF96)
               ? *(const u32 *)(head_dst + 0x1A1Cu) : 0u;

    u32 reloc_lo[5], reloc_delta[5];
    int nr = 0;
    u8 used_mask = 0;
    u32 prev_va = head_dst, prev_fstart = 0, cur_file = head_bytes, cur_sec = head_sec;

    for (int k = bg_free ? 0 : 1; k < 5 && cur_file < fsize; k++) {
        u32 seg_lo = k_spills[k].lo, seg_hi = k_spills[k].hi, seg_sz = seg_hi - seg_lo;
        u32 split_off = 0x1A24u;
        for (u32 si = 0; si < 1021u; si++) {
            if (wh[si] != 0u) {
                u32 st = 0x1A24u + offs[si];
                if (st <= cur_file && st > split_off) split_off = st;
            }
        }
        if (fb_off && fb_off <= cur_file && fb_off > split_off) split_off = fb_off;

        u32 straddle = cur_file - split_off;
        u32 prefix = (straddle + 3u) & ~3u;
        if (prefix >= seg_sz) return 0;
        u32 room = seg_sz - prefix, rem_file = fsize - cur_file;
        u32 read_bytes = (rem_file <= room) ? rem_file : (room & ~0x7ffu);
        if (read_bytes == 0) return 0;

        cache_invalidate_range(seg_lo, seg_hi);
        u32 seg_split_va = seg_lo + (prefix - straddle);
        if (straddle) fn_memcpy((void *)seg_split_va, (const void *)(prev_va + (split_off - prev_fstart)), straddle);

        cd_read_strict(lba + cur_sec, (void *)(seg_lo + prefix), read_bytes);

        reloc_lo[nr] = split_off;
        reloc_delta[nr] = seg_split_va - (head_dst + split_off);
        nr++;
        used_mask |= (u8)(1u << k);
        prev_va = seg_split_va;
        prev_fstart = split_off;
        cur_file += read_bytes;
        cur_sec += read_bytes >> 11;
    }
    loading_bar_pump();
    if (cur_file < fsize) return 0;

    for (u32 si = 0; si < 1021u; si++) {
        if (wh[si] != 0u) {
            u32 st = 0x1A24u + offs[si];
            offs[si] = apply_reloc(st, reloc_lo, reloc_delta, nr) - 0x1A24u;
        }
    }
    if (fb_off) *(u32 *)(head_dst + 0x1A1Cu) = apply_reloc(fb_off, reloc_lo, reloc_delta, nr);
    *out_mask = used_mask;
    return head_bytes;
}

/* Shared helper for 2 MB mode: keep surviving fighter in slot `keep_s` and load newcomer `new_id`.
 * flags: bits 0..7 = new_id, bit 8 = allow_spill, bit 9 = new_is_full, bit 10 = keep_is_full. */
static int __attribute__((noinline)) load_complementary_slot(int keep_s, u32 keep_len, u32 flags, u32 new_len) {
    struct kof96_scalars *sc = g_sc;
    u8 new_id = (u8)(flags & 0xffu);
    u8 new_is_full = (u8)((flags >> 9) & 1u);
    u8 keep_is_full = (u8)((flags >> 10) & 1u);
    if (sc->slot_spill_mask[keep_s] && sc->slot_base[keep_s] == P1_HUFF_ADDR) return -1;
    u32 new_aligned = (new_len + 3u) & ~3u;
    u32 dst_new;
    int ns = 1 - keep_s;
    if (sc->slot_base[keep_s] == P1_HUFF_ADDR) {
        u32 keep_end = P1_HUFF_ADDR + ((keep_len + 3u) & ~3u);
        if (keep_end + new_aligned <= F1D_HUFF_ADDR) {
            sc->slot_end[keep_s]  = keep_end;
            sc->slot_full[keep_s] = keep_is_full;
            dst_new = keep_end;
        } else if ((flags & 0x100u) && !sc->slot_spill_mask[keep_s]) {
            u8 spm = 0;
            u32 hb = load_huff_spilled(new_id, keep_end, F1D_HUFF_ADDR - keep_end, bg_is_free(), &spm);
            if (!hb) return -1;
            sc->slot_end[keep_s]  = keep_end;
            sc->slot_full[keep_s] = keep_is_full;
            set_slot(ns, SLOT_F(new_id, 1, spm), keep_end, hb);
            return ns;
        } else {
            return -1;
        }
    } else if (P1_HUFF_ADDR + new_aligned <= sc->slot_base[keep_s]) {
        dst_new = P1_HUFF_ADDR;
    } else {
        return -1;
    }
    load_huff_raw(new_id, dst_new, new_len);
    set_slot(ns, SLOT_F(new_id, new_is_full, 0), dst_new, new_len);
    return ns;
}

/* Only the pairs that need more than the fixed gaps have variants.
 * The archive starts at the bottom of the pool. Its offsets already
 * point to the final locations, including aliases and NF96 entries. */
static const struct variant { u8 left, right, slot, sectors; u16 lba; } variants[] = {
#include "dynamic_banks.h"
};

void hook_load_huff_pair(int p1_arg, int p2_arg) {
    u8 id1 = (u8)(p1_arg & 0xff);
    u8 id2 = (u8)(p2_arg & 0xff);
    BC(0x40, (id1 << 8) | id2);

    if (g_has_8mb) {
        u32 p1_addr, p2_addr;
        EXT8->load_huff_pair(id1, id2, &p1_addr, &p2_addr);
        HUFF_SLOT_ID[0] = id1;
        HUFF_SLOT_ID[1] = id2;
        finish_huff_pair(p1_addr, p2_addr, 1, 1);
        return;
    }

    struct kof96_scalars *sc = g_sc;
    u8 loc[4];
    u32 full1 = 0, full2 = 0;
    resolve_huff_info(id1, loc, &full1);
    resolve_huff_info(id2, loc, &full2);

    if (id1 == id2) {
        /* HOW TO PLAY (GAME_MODE==2) uses P2_HUFF_ADDR (0x800e6c8c) as scratch for tutorial TIMs,
         * so cap its mirror load to TIER1_MAX_SIZE to stay strictly below 0x800e6c8c! */
        u32 cap = (GAME_MODE == 2u) ? TIER1_MAX_SIZE : HUFF_POOL_SIZE;
        u8  want_full = (full1 <= cap);
        u32 load_len  = want_full ? full1 : cap;
        int s = find_slot(id1);
        if (s >= 0 && ((want_full && !g_slot_full[s]) || g_slot_end[s] > P1_HUFF_ADDR + cap || sc->slot_spill_mask[s])) s = -1;
        u32 base = (s >= 0) ? g_slot_base[s] : P1_HUFF_ADDR;
        if (s < 0) {
            load_huff_raw(id1, base, cap);
        }
        set_slot(0, SLOT_F(id1, want_full, 0), base, load_len);
        set_slot(1, 0xffu, 0, 0);
        sc->stg_buf = 0;
        finish_huff_pair(base, base, want_full, want_full);
        return;
    }

    u32 f1a = (full1 + 3u) & ~3u;
    u32 f2a = (full2 + 3u) & ~3u;
    int bg_free = bg_is_free();
    for (unsigned i = 0; !bg_free && !g_arcade_frames_off && i < sizeof variants / sizeof *variants; i++) {
        const struct variant *v = &variants[i];
        if (id1 != v->left || id2 != v->right) continue;
        fn_loading_tick();
        hook_cdda_stop();
        sc->stg_buf = 0;
        cache_invalidate_range(P1_HUFF_ADDR,F1D_HUFF_ADDR);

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
        set_slot(slot,SLOT_F(slot?id2:id1,1,0x80),P1_HUFF_ADDR,head);
        set_slot(1-slot,SLOT_F(other,1,0),next,size);
        finish_huff_pair(sc->slot_base[0],sc->slot_base[1],1,1);
        return;
    }
    /* Every other overflow pair can use the original fixed gaps.
     * A cached tier-one prefix cannot stand in for a complete bank. */
    int use_spill = f1a + f2a > HUFF_POOL_SIZE;
    u8 is_full1 = 1, is_full2 = 1;
    u32 len1 = full1, len2 = full2;
    int p1_s = find_slot(id1);
    int p2_s = find_slot(id2);
    if (p1_s >= 0 && !g_slot_full[p1_s]) p1_s = -1;
    if (p2_s >= 0 && !g_slot_full[p2_s]) p2_s = -1;

    if (p1_s >= 0 && p2_s < 0) {
        p2_s = load_complementary_slot(p1_s, len1, (u32)id2 | ((u32)use_spill << 8) | ((u32)is_full2 << 9) | ((u32)is_full1 << 10), len2);
    } else if (p2_s >= 0 && p1_s < 0) {
        p1_s = load_complementary_slot(p2_s, len2, (u32)id1 | ((u32)use_spill << 8) | ((u32)is_full1 << 9) | ((u32)is_full2 << 10), len1);
    }

    if (p1_s < 0 || p2_s < 0) {
        if (use_spill) {
            u32 base2 = P1_HUFF_ADDR + f1a;
            u8 spm = 0;
            load_huff_raw(id1, P1_HUFF_ADDR, full1);
            u32 hb = load_huff_spilled(id2, base2, F1D_HUFF_ADDR - base2, bg_free, &spm);
            if (hb) {
                set_slot(0, SLOT_F(id1, 1, 0), P1_HUFF_ADDR, full1);
                set_slot(1, SLOT_F(id2, 1, spm), base2, hb);
                p1_s = 0; p2_s = 1;
            } else {
                is_full1 = (full1 <= TIER1_MAX_SIZE); len1 = is_full1 ? full1 : TIER1_MAX_SIZE;
                is_full2 = (full2 <= TIER1_MAX_SIZE); len2 = is_full2 ? full2 : TIER1_MAX_SIZE;
            }
        }
        if (p1_s < 0 || p2_s < 0) {
            u32 base2 = P1_HUFF_ADDR + ((len1 + 3u) & ~3u);
            load_huff_raw(id1, P1_HUFF_ADDR, len1);
            load_huff_raw(id2, base2, len2);
            set_slot(0, SLOT_F(id1, is_full1, 0), P1_HUFF_ADDR, len1);
            set_slot(1, SLOT_F(id2, is_full2, 0), base2, len2);
            p1_s = 0; p2_s = 1;
        }
    }

    /* Sprite decoder (0x8001de38 -> 0x8001e228) maps cid+1 via HUFF_SLOT_ID[0..1]
     * to index 0x8008796c[slot] (P1_HUFF_PTR / P2_HUFF_PTR), so slot 0 MUST always
     * hold id1 (P1) and slot 1 MUST always hold id2 (P2)! */
    if (p1_s != 0) {
        u32 b0 = sc->slot_base[0], e0 = sc->slot_end[0];
        u8  f0 = sc->slot_full[0], m0 = sc->slot_spill_mask[0];
        set_slot(0, SLOT_F(id1, sc->slot_full[1], sc->slot_spill_mask[1]), sc->slot_base[1], sc->slot_end[1] - sc->slot_base[1]);
        set_slot(1, SLOT_F(id2, f0, m0), b0, e0 - b0);
    }
    sc->stg_buf = 0;
    finish_huff_pair(sc->slot_base[0], sc->slot_base[1], sc->slot_full[0], sc->slot_full[1]);
}

/* --- Hook 6: Smart VAB CD-to-SPU loader (replaces 0x8002d670) --- */
void hook_vab_cd_to_spu(int vab_idx, int vab_id, void *vh_dst, u32 spu_addr) {
    u32 scratch = g_vab_scratch;
    if (!scratch) {
        u8 loc[4];
        u32 fsz = 0;
        resolve_path(VAB_PATHS[vab_idx], loc, &fsz);
        /* Keep K96Z-compressed >53 KB VABs (29=ANA_S, 39=DEMO) in P1_HUFF_ADDR so unpack never overflows 0x801a3228 */
        scratch = (vab_idx != 29 && vab_idx != 39 && (vab_id == 3 || fsz <= 0xa000u)) ? 0x801a3228u : P1_HUFF_ADDR;
    }
    BC(0x51, vab_idx);
    hook_cd_read_file(VAB_PATHS[vab_idx], (void *)scratch);
    BC(0x52, vab_id);
    u32 vh_size = (((u32)*(u8 *)(scratch + 0x12u)) << 9) + 0xa20u;
    fn_memcpy(vh_dst, (void *)scratch, vh_size);
    *(volatile s16 *)0x800868b8 = fn_SsVabOpenHeadSt(vh_dst, vab_id, spu_addr);
    *(volatile s16 *)0x80160294 = fn_SsVabTransBody((void *)(scratch + vh_size), vab_id);
    BC(0x53, vab_id);
    fn_SsVabTransComp(1);
    BC(0x54, vab_id);
}

/* --- Hook 7: Smart partial VAB loader (replaces 0x8002e51c) --- */
static __attribute__((noinline)) void vab_load_slot_ex(int slot, int spu_idx, int char_id) {
    u32 base = (GAME_MODE & 1) ? 0x30550u : 0x31910u;
    fn_vab_load_slot(slot,
                     (void *)((slot == 6) ? 0x80163f6cu : 0x80164f8cu),
                     base + (spu_idx ? 0x26c90u : 0u),
                     char_id);
}

static u32 pick_vab_scratch(int p1_id, int p2_id) {
    struct kof96_scalars *sc = g_sc;
    if (g_has_8mb) return P1_HUFF_ADDR;
    if (sc->stg_buf) return sc->stg_lo;
    int s1 = find_slot((u8)(p1_id + 1));
    int s2 = find_slot((u8)(p2_id + 1));
    if ((s1 >= 0) != (s2 >= 0)) {
        int ks = (s1 >= 0) ? s1 : s2;
        if (sc->slot_base[ks] == P1_HUFF_ADDR) {
            u32 end = (sc->slot_end[ks] + 3u) & ~3u;
            if (end + 0x28000u <= F1D_HUFF_ADDR) return end;
        }
    }
    return P1_HUFF_ADDR;
}

void hook_load_vabs(int p1_id, int p2_id) {
    s16 cur1 = VAB_P1_SLOT, cur2 = VAB_P2_SLOT;
    BC(0x50, (p1_id << 8) | p2_id);

    volatile int8_t *vc = VAB_SLOT_CHAR;
    if (cur1 != -1 && cur2 != -1) {
        int c1 = vc[cur1], c2 = vc[cur2];
        if (c1 == p1_id && c2 == p2_id) return;
        if (c1 == p2_id && c2 == p1_id) {
            VAB_P1_SLOT = cur2;
            VAB_P2_SLOT = cur1;
            return;
        }
    }

    /* Pick safe VAB scratch buffer that does NOT clobber a surviving fighter's HUFF
     * or overflow into F1D_HUFF_ADDR (max fighter VAB is 162,416 B < 0x28000). */
    struct kof96_scalars *sc = g_sc;
    sc->vab_scratch = pick_vab_scratch(p1_id, p2_id);

    if (p1_id != p2_id && (cur1 != -1 || cur2 != -1) &&
        vc[6] != 0x0c && vc[7] != 0x0c) {
        for (int ks = 6; ks <= 7; ks++) {
            int ck = vc[ks];
            int p1_kept = (ck == p1_id);
            int load_id = p1_kept ? p2_id : p1_id;
            if ((p1_kept || ck == p2_id) && load_id != 0x0c) {
                int repl = 13 - ks;
                fn_vab_close(repl);
                VAB_P1_SLOT = p1_kept ? ks : repl;
                VAB_P2_SLOT = p1_kept ? repl : ks;
                vab_load_slot_ex(repl, repl - 6, load_id);
                sc->vab_scratch = 0;
                return;
            }
        }
    }

    if (p1_id == p2_id) {
        int slot = (p1_id == 0x0c) ? 6 : 7;
        VAB_P1_SLOT = slot;
        VAB_P2_SLOT = slot;
        vab_load_slot_ex(slot, slot - 6, p1_id);
        fn_vab_close(13 - slot);
    } else {
        fn_vab_close(6);
        fn_vab_close(7);
        VAB_P1_SLOT = 6;
        VAB_P2_SLOT = 7;
        int swap = (p2_id == 0x0c);
        for (int i = 0; i < 2; i++) {
            int p = swap ^ i;
            vab_load_slot_ex(6 + p, p ^ swap, p ? p2_id : p1_id);
        }
    }
    sc->vab_scratch = 0;
}
