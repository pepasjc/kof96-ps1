/* 8 MB-Only Upper-RAM Overlay (Zone C2: 0x807FA000..0x807FE000, 16 KB).
 *
 * Copied once at boot by kof96_init() ONLY when psx_probe_8mb_default() detects
 * 8 MB RAM, followed by psx_flush_cache(). Zero 2 MB resident RAM cost!
 *
 * 3-Zone 8 MB Architecture (0x80200000..0x80800000 = 6,144 KB):
 *   Zone A  (0x80200000 .. zone_b_base, ~1,380 KB):
 *       Permanent contiguous boot-preloaded UI, overlays, palettes, VABs, HUD,
 *       logos, winner screens, and stage MDT/TIM sprites. NEVER evicted.
 *       Streamed once at boot in 128 KB (64-sector) sequential 2x CD chunks via
 *       lower-2 MB bounce buffer (P1_HUFF_ADDR < 0x80200000) with direct GP0 0x02
 *       progress bar between chunks, SELECT skip, and 0.0 s soft-reset reuse!
 *   Zone B  (zone_b_base .. 0x807F8000, ~4,730 KB):
 *       Unified dynamic match + elastic stage arena holding fighter HUFFs (exact
 *       byte length, 4-byte aligned, incl. Alt Iori & Alt Athena), K96Z-compressed
 *       fighter small files, and K96Z-compressed stage BG/STBG/STxx_0,1.BIN files.
 *       LRU eviction of oldest unpinned entries + fast in-place compaction.
 *   Zone C1 (0x807F8000 .. 0x807FA000, 8 KB):  ext_ram_meta (384 Zone B entries)
 *   Zone C2 (0x807FA000 .. 0x807FE000, 16 KB): this overlay + Zone A table.
 */
#include <stdint.h>
#include "kof96_state.h"

typedef uint8_t  u8;
typedef uint16_t u16;
typedef uint32_t u32;
typedef int32_t  s32;

_Static_assert(sizeof(struct ext_ram_meta) <= EXT_META_SIZE, "ext_ram_meta exceeds 8 KB Zone C1");

/* Resident K0 & SLPS_008.34 helpers (resolved at link time by tools/build.py) */
extern u32   resolve_path(char *path, u8 loc[4], u32 *out_size);
extern u32   resolve_huff_info(u8 id, u8 loc[4], u32 *out_size);
extern u32   serve_from_buf(u32 dst, const u8 *src, u32 sz);
extern int   cd_read_run(const u8 loc[4], u32 nsec, void *dst);
extern void  cd_read_sectors_exact(const u8 loc[4], u32 lba, void *dst_ptr, u32 size);
extern void  loading_bar_pump(void);
extern void  hook_cdda_stop(void);
extern void *fn_memcpy(void *, const void *, u32);
extern void *fn_CdIntToPos(int, void *);
extern void  fn_loading_tick(void);

#define fn_PadRead       ((u32 (*)(int))0x8004278cu)

#define P1_HUFF_ADDR     0x800879a4u
#define P1_HUFF_PTR      (*(volatile u32 *)0x8008796cu)
#define P2_HUFF_PTR      (*(volatile u32 *)0x80087970u)
#define HUFF_PATHS       ((char **)0x8004bb40u)
#define ROUND_NUM        (*(volatile u8 *)0x80160280u)
#define g_preload_state  (*(volatile u8 *)ST_PRELOAD_STATE)

/* Build-patched Zone A header & sorted (lba, size, ram_off) descriptor table.
 * Non-zero initializers ensure .data placement so build.py can patch them cleanly! */
volatile struct za_hdr g_za_hdr = { 1u, 0u, 0u, 0u, ZONE_A_BASE, 0u };
volatile struct za_ent g_za_ents[ZA_MAX] = { { 1u, 0u, 0u } };

/* Forward declarations for API dispatch table */
static void ext8_init(void);
static void ext8_boot_preload(void);
static int  ext8_file_get(u32 lba, void *dst, u32 *out_raw_size);
static void ext8_file_put(u32 lba, const void *src, u32 size);
static void ext8_load_huff_pair(u8 id1, u8 id2, u32 *out_p1, u32 *out_p2);
static void ext8_on_load_state(s32 load_st, u8 round_num, u8 game_mode);

/* Pinned at exact EXT_CODE_BASE (0x807FA000) via .rodata.start */
const struct ext8_api g_ext8_api __attribute__((section(".rodata.start"), used)) = {
    ext8_init,
    ext8_boot_preload,
    ext8_file_get,
    ext8_file_put,
    ext8_load_huff_pair,
    ext8_on_load_state,
};

/* --- Direct GP0 0x02 VRAM fill (strictly between CdRead chunks, NEVER DMA2/VSync!) --- */
static __attribute__((noinline)) void r8_gp0_fill(u32 bgr, u32 xy, u32 wh) {
    volatile u32 *gp0 = (volatile u32 *)0x1F801810u;
    volatile u32 *gp1 = (volatile u32 *)0x1F801814u;
    while ((*gp1 & 0x04000000u) == 0u) {}
    *gp1 = 0x04000000u;
    *gp0 = 0x02000000u | bgr;
    *gp0 = xy;
    *gp0 = wh;
}

static __attribute__((noinline)) void draw_boot_bar(u32 done, u32 total) {
    volatile u32 *gp1 = (volatile u32 *)0x1F801814u;
    *gp1 = 0x03000000u; /* Ensure display is enabled so progress bar is visible */

    u32 w = 0u;
    if (total > 0u) {
        for (u32 acc = done * 196u; acc >= total; acc -= total) w++;
        if (w > 196u) w = 196u;
    }
    /* KOF '96 boots in 256x240 display mode: center 204 px frame at x=26..230 on BOTH
     * VRAM pages (y=204 and y=444) so whichever buffer is scanned out looks crisp! */
    for (u32 page = 0u; page < 2u; page++) {
        u32 y = 204u + page * 240u;
        r8_gp0_fill(0x00504030u, (y << 16) | 26u, (12u << 16) | 204u);        /* outer frame */
        r8_gp0_fill(0x00140E0Au, ((y + 1u) << 16) | 28u, (10u << 16) | 200u); /* dark track */
        if (w > 0u) {
            r8_gp0_fill(0x0018A8F8u, ((y + 2u) << 16) | 30u, (8u << 16) | w); /* gold-orange fill */
            r8_gp0_fill(0x0070E8FFu, ((y + 2u) << 16) | 30u, (2u << 16) | w); /* top highlight */
        }
    }
}

static __attribute__((noinline)) void clear_boot_bar(void) {
    for (u32 page = 0u; page < 2u; page++) {
        u32 y = 204u + page * 240u;
        r8_gp0_fill(0x00000000u, (y << 16) | 26u, (12u << 16) | 204u);
    }
}

static __attribute__((noinline)) u32 vid_to_tag(u8 vid) {
    if (vid >= 1u && vid <= 29u) return 1u << (vid - 1u);
    return 0u;
}

/* --- Boot initialization with 0.0 s soft-reset Zone A reuse --- */
static void ext8_init(void) {
    struct ext_ram_meta *ex = g_ext;
    u32 ram_bytes = g_za_hdr.ram_bytes;
    u32 zb_base   = g_za_hdr.zone_b_base;

    if (g_za_hdr.n_sectors > 0u &&
        ram_bytes >= 4u &&
        zb_base >= ZONE_A_BASE &&
        zb_base < ZONE_B_END &&
        ex->za_magic == ZA_MAGIC &&
        ex->za_fp == g_za_hdr.fingerprint &&
        ex->za_bytes == ram_bytes &&
        ex->zone_b_base == zb_base &&
        *(const volatile u32 *)ZONE_A_BASE == ex->za_head_word &&
        *(const volatile u32 *)(ZONE_A_BASE + ram_bytes - 4u) == ex->za_tail_word) {
        /* 0.0 s soft-reset reuse: Zone A is intact in 0x80200000..zone_b_base!
         * Reset only Zone B & telemetry for a clean new session. */
        ex->zb_magic       = ZB_MAGIC;
        ex->zb_ptr         = zb_base;
        ex->zb_cnt         = 0u;
        ex->lru_tick       = 0u;
        ex->cur_tag        = 0u;
        ex->team_pin_mask  = 0u;
        ex->za_hits        = 0u;
        ex->zb_hits        = 0u;
        ex->zb_misses      = 0u;
        ex->zb_evicts      = 0u;
        ex->zb_compacts    = 0u;
        ex->cd_reads_match = 0u;
        ex->za_preloaded   = 2u; /* Soft-reset reused! */
        return;
    }

    /* Cold boot (or different build fingerprint): zero Zone C1 metadata cleanly */
    u32 *p = (u32 *)ex;
    u32 *e = (u32 *)(ex + 1);
    while (p < e) *p++ = 0u;
    ex->zone_b_base = ZONE_A_BASE;
    ex->zb_ptr      = ZONE_A_BASE;
    ex->zb_magic    = ZB_MAGIC;
}

/* --- 1-shot sequential 2x CD boot preload into Zone A (0x80200000+) --- */
static void ext8_boot_preload(void) {
    struct ext_ram_meta *ex = g_ext;
    if (ex->za_preloaded != 0u) return;
    ex->za_preloaded = 3u; /* Default to skipped if aborted early */

    u32 start_lba = g_za_hdr.start_lba;
    u32 n_sectors = g_za_hdr.n_sectors;
    u32 cnt       = g_za_hdr.count;
    u32 ram_bytes = g_za_hdr.ram_bytes;
    u32 zb_base   = g_za_hdr.zone_b_base;

    if (n_sectors == 0u || cnt == 0u || cnt > ZA_MAX || ram_bytes < 4u) return;
    if (ZONE_A_BASE + (n_sectors << 11) > ZONE_B_END) return;
    if (zb_base < ZONE_A_BASE + ram_bytes || zb_base >= ZONE_B_END) return;

    hook_cdda_stop();
    draw_boot_bar(0u, n_sectors);

    /* Stream in 64-sector (128 KB) sequential 2x chunks via < 2 MB bounce buffer */
    u8 loc[4];
    u32 done = 0u;
    while (done < n_sectors) {
        if (done >= 64u) {
            u32 pad = fn_PadRead(1);
            if ((pad & 0xFFFFu) != 0xFFFFu && (pad & 0x0100u)) {
                /* SELECT held: abort boot preload cleanly & use entire 8 MB as Zone B */
                clear_boot_bar();
                return;
            }
        }
        u32 chunk = n_sectors - done;
        if (chunk > 64u) chunk = 64u;
        fn_CdIntToPos((int)(start_lba + done), loc);
        while (cd_read_run(loc, chunk, (void *)P1_HUFF_ADDR) != 0) {}
        fn_memcpy((void *)(ZONE_A_BASE + (done << 11)), (const void *)P1_HUFF_ADDR, chunk << 11);
        done += chunk;
        draw_boot_bar(done, n_sectors);
    }

    /* Compact Zone A left-to-right in-place to reclaim per-file sector padding (~218 KB!).
     * Entries are sorted by ascending LBA, so dst <= src ALWAYS holds (overlap-safe!). */
    for (u32 i = 0u; i < cnt; i++) {
        u32 src = ZONE_A_BASE + ((g_za_ents[i].lba - start_lba) << 11);
        u32 dst = ZONE_A_BASE + g_za_ents[i].ram_off;
        u32 sz  = (g_za_ents[i].size + 3u) & ~3u;
        if (dst != src) {
            fn_memcpy((void *)dst, (const void *)src, sz);
        }
    }

    ex->za_head_word = *(const volatile u32 *)ZONE_A_BASE;
    ex->za_tail_word = *(const volatile u32 *)(ZONE_A_BASE + ram_bytes - 4u);
    ex->za_bytes     = ram_bytes;
    ex->za_fp        = g_za_hdr.fingerprint;
    ex->zone_b_base  = zb_base;
    ex->zb_ptr       = zb_base;
    ex->zb_cnt       = 0u;
    ex->za_magic     = ZA_MAGIC;
    ex->za_preloaded = 1u;

    clear_boot_bar();
}

/* --- Zone A O(log N) binary search --- */
static const volatile struct za_ent * __attribute__((noinline)) za_find(u32 lba) {
    if (g_ext->za_magic != ZA_MAGIC) return 0;
    u32 lo = 0u, hi = g_za_hdr.count;
    while (lo < hi) {
        u32 mid = (lo + hi) >> 1;
        u32 ml  = g_za_ents[mid].lba;
        if (ml == lba) return &g_za_ents[mid];
        if (ml < lba) lo = mid + 1u;
        else          hi = mid;
    }
    return 0;
}

/* --- Unified Zone B lookup, LRU eviction & in-place compactor --- */
static struct zb_entry * __attribute__((noinline)) zb_find(u32 key) {
    struct ext_ram_meta *ex = g_ext;
    u32 cnt = ex->zb_cnt;
    struct zb_entry *e = ex->zb;
    for (u32 i = 0u; i < cnt; i++, e++) {
        if (e->key == key && e->size != 0u) {
            e->lru = ++ex->lru_tick;
            return e;
        }
    }
    return 0;
}

/* Evict oldest unpinned entries and compact Zone B in-place so `need` aligned bytes
 * fit at `ex->zb_ptr` with `< ZB_MAX` entries. Returns allocated ptr or 0 on failure. */
static u32 __attribute__((noinline)) zb_alloc(u32 need, u32 soft_pin, u32 hard_pin) {
    struct ext_ram_meta *ex = g_ext;
    u32 base = ex->zone_b_base;
    u32 cap  = ZONE_B_END - base;
    if (need == 0u || need > cap) return 0u;

    /* Fast bump path: fits without compaction! */
    if (ex->zb_cnt < ZB_MAX && ex->zb_ptr + need <= ZONE_B_END) {
        return ex->zb_ptr;
    }

    /* Compute currently live bytes & count */
    u32 cnt = ex->zb_cnt;
    u32 live_bytes = 0u, live_cnt = 0u;
    for (u32 i = 0u; i < cnt; i++) {
        u32 sz = ex->zb[i].size;
        if (sz != 0u) {
            live_bytes += (sz + 3u) & ~3u;
            live_cnt++;
        }
    }

    /* Evict oldest LRU unpinned entries until `need` fits (and < ZB_MAX entries).
     * First pass respects soft_pin (entire active 6-fighter team); second pass relaxes
     * to hard_pin (only the active P1/P2 pair currently being loaded). */
    for (int pass = 0; pass < 2 && (live_bytes + need > cap || live_cnt >= ZB_MAX); pass++) {
        u32 pin = (pass == 0) ? (soft_pin | hard_pin) : hard_pin;
        while (live_bytes + need > cap || live_cnt >= ZB_MAX) {
            int victim = -1;
            u32 best_lru = 0xffffffffu;
            for (u32 i = 0u; i < cnt; i++) {
                struct zb_entry *e = &ex->zb[i];
                if (e->size == 0u) continue;
                if ((e->tag & pin) != 0u) continue;
                if (e->lru < best_lru) {
                    best_lru = e->lru;
                    victim = (int)i;
                }
            }
            if (victim < 0) break;
            u32 vsz = (ex->zb[victim].size + 3u) & ~3u;
            ex->zb[victim].size = 0u;
            live_bytes -= vsz;
            live_cnt--;
            ex->zb_evicts++;
        }
    }

    /* Compact all surviving entries left-to-right from zone_b_base.
     * Invariant: entries are strictly ordered by ascending ptr, so wp <= old_ptr ALWAYS! */
    u32 wp = base, wc = 0u;
    u32 p1_cur = P1_HUFF_PTR, p2_cur = P2_HUFF_PTR;
    for (u32 i = 0u; i < cnt; i++) {
        struct zb_entry *src = &ex->zb[i];
        u32 sz = src->size;
        if (sz == 0u) continue;
        u32 aligned = (sz + 3u) & ~3u;
        u32 old_ptr = src->ptr;
        if (wp != old_ptr) {
            fn_memcpy((void *)wp, (const void *)old_ptr, aligned);
            if (p1_cur == old_ptr) { P1_HUFF_PTR = wp; p1_cur = wp; }
            if (p2_cur == old_ptr) { P2_HUFF_PTR = wp; p2_cur = wp; }
        }
        struct zb_entry *dst_e = &ex->zb[wc];
        dst_e->key  = src->key;
        dst_e->ptr  = wp;
        dst_e->size = sz;
        dst_e->tag  = src->tag;
        dst_e->lru  = src->lru;
        wc++;
        wp += aligned;
    }
    ex->zb_ptr = wp;
    ex->zb_cnt = wc;
    ex->zb_compacts++;

    if (wc >= ZB_MAX || wp + need > ZONE_B_END) return 0u;
    return wp;
}

static u32 __attribute__((noinline)) zb_insert(u32 key, const void *src, u32 size, u32 tag, u32 soft_pin, u32 hard_pin) {
    struct zb_entry *existing = zb_find(key);
    if (existing) return existing->ptr;

    u32 aligned = (size + 3u) & ~3u;
    u32 dst = zb_alloc(aligned, soft_pin, hard_pin);
    if (!dst) return 0u;

    fn_memcpy((void *)dst, src, size);
    struct ext_ram_meta *ex = g_ext;
    struct zb_entry *e = &ex->zb[ex->zb_cnt++];
    e->key  = key;
    e->ptr  = dst;
    e->size = size;
    e->tag  = tag;
    e->lru  = ++ex->lru_tick;
    ex->zb_ptr = dst + aligned;
    return dst;
}

/* --- Public API: file get / put (Zones A + B) --- */
static int ext8_file_get(u32 lba, void *dst, u32 *out_raw_size) {
    struct ext_ram_meta *ex = g_ext;
    const volatile struct za_ent *ae = za_find(lba);
    if (ae) {
        ex->za_hits++;
        *out_raw_size = serve_from_buf((u32)dst, (const u8 *)(ZONE_A_BASE + ae->ram_off), ae->size);
        return 1;
    }
    struct zb_entry *ze = zb_find(lba);
    if (ze) {
        ex->zb_hits++;
        *out_raw_size = serve_from_buf((u32)dst, (const u8 *)ze->ptr, ze->size);
        return 1;
    }
    ex->zb_misses++;
    if (ROUND_NUM > 0u) ex->cd_reads_match++;
    return 0;
}

static void ext8_file_put(u32 lba, const void *src, u32 size) {
    if (size == 0u || size > 0x100000u) return;
    if (za_find(lba) || zb_find(lba)) return;
    struct ext_ram_meta *ex = g_ext;
    u32 tag = ex->cur_tag;
    zb_insert(lba, src, size, tag, ex->team_pin_mask | tag, tag);
}

/* --- Helper: read a contiguous span from CD into lower-2 MB bounce buffer --- */
static void __attribute__((noinline)) read_span_bounce(u32 lba, u32 nsec) {
    u8 loc[4];
    fn_loading_tick();
    hook_cdda_stop();
    fn_CdIntToPos((int)lba, loc);
    while (cd_read_run(loc, nsec, (void *)P1_HUFF_ADDR) != 0) {}
    loading_bar_pump();
}

static u32 __attribute__((noinline)) ensure_huff_loaded(u8 vid, u32 soft_pin, u32 hard_pin) {
    u32 key = ZB_KEY_HUFF | (u32)vid;
    struct zb_entry *ze = zb_find(key);
    if (ze) {
        g_ext->zb_hits++;
        return ze->ptr;
    }
    g_ext->zb_misses++;
    if (ROUND_NUM > 0u) g_ext->cd_reads_match++;

    u8 loc[4];
    u32 fsize = 0u;
    u32 lba = resolve_huff_info(vid, loc, &fsize);
    fn_loading_tick();
    hook_cdda_stop();
    cd_read_sectors_exact(loc, lba, (void *)P1_HUFF_ADDR, fsize);
    loading_bar_pump();

    u32 tag = vid_to_tag(vid);
    return zb_insert(key, (const void *)P1_HUFF_ADDR, fsize, tag, soft_pin | tag, hard_pin | tag);
}

/* --- Public API: load BOTH P1 & P2 HUFFs cleanly (re-resolves pointers after any compaction!) --- */
static void ext8_load_huff_pair(u8 id1, u8 id2, u32 *out_p1, u32 *out_p2) {
    u32 hard_pin = vid_to_tag(id1) | vid_to_tag(id2);
    u32 soft_pin = g_ext->team_pin_mask | hard_pin;

    (void)ensure_huff_loaded(id1, soft_pin, hard_pin);
    if (id2 != id1) {
        (void)ensure_huff_loaded(id2, soft_pin, hard_pin);
    }

    /* Re-read BOTH pointers AFTER any compaction during id2's allocation! */
    struct zb_entry *e1 = zb_find(ZB_KEY_HUFF | (u32)id1);
    struct zb_entry *e2 = (id2 == id1) ? e1 : zb_find(ZB_KEY_HUFF | (u32)id2);
    *out_p1 = e1 ? e1->ptr : P1_HUFF_ADDR;
    *out_p2 = e2 ? e2->ptr : P1_HUFF_ADDR;
}

/* --- Ascending-LBA 1-shot 8 MB Team Play preloader (supports normal + Alt Iori & Alt Athena!) --- */
static void __attribute__((noinline)) preload_team_8mb(void) {
    static const u16 tabs[13] = {
        0xd670u, 0xc5e8u, 0xc174u, 0xc1fcu, /* 0..3: VAB, SQ, ACT, PIC */
        0xc07cu, 0xc0f0u, 0xbbb8u,          /* 4..6: COL A, COL B, BK */
        0xc3c0u, 0xc2d8u, 0xc4a8u,          /* 7..9: P1 BIN, GT, PARA */
        0xc434u, 0xc34cu, 0xc51cu,          /* 10..12: P2 BIN, GT, PARA */
    };

    u32 sm0 = 0u, sm1 = 0u;
    for (int m = 0; m < 3; m++) {
        sm0 |= (1u << ((const u8 *)0x8019ae03u)[m]);
        sm1 |= (1u << ((const u8 *)0x8019ae17u)[m]);
    }
    u32 all_cids = sm0 | sm1;
    u32 pin_mask = all_cids;
    g_ext->team_pin_mask = pin_mask;

    /* Sweep fighters P00..P1C in strict ascending LBA order */
    for (u8 cid = 0u; cid < 29u; cid++) {
        u32 bit = 1u << cid;
        if (!(all_cids & bit)) continue;

        u8 vid = (u8)(cid + 1u);
        int huff_hit = (zb_find(ZB_KEY_HUFF | (u32)vid) != 0);

        u8 loc[4];
        u32 huff_sz = 0u;
        u32 huff_lba = resolve_huff_info(vid, loc, &huff_sz);

        u32 lbas[14], szs[14];
        u32 min_sm = 0xffffffffu, max_end = 0u;
        int nf = 0, sm_miss = 0;

        for (int k = 0; k < 14; k++) {
            if (k >= 8 && !(((k < 11) ? sm0 : sm1) & bit)) continue;
            char *p = (k == 0)
                ? ((char **)0x801d874cu)[cid]
                : ((char **)(0x80040000u | tabs[k - 1]))[cid];
            u32 sz, lba = resolve_path(p, loc, &sz);
            lbas[nf] = lba;
            szs[nf++] = sz;
            if (!za_find(lba) && !zb_find(lba)) sm_miss = 1;
            u32 end_lba = lba + ((sz + 2047u) >> 11);
            if (lba < min_sm) min_sm = lba;
            if (end_lba > max_end) max_end = end_lba;
        }
        if (huff_hit && !sm_miss) continue;

        u32 base_lba = min_sm;
        /* The small files precede the HUFF, so a single read can stop
         * at either the stock prefix or the end of the arcade bank. */
        u32 end = huff_lba + ((huff_sz + 2047u) >> 11);
        int one_shot = !huff_hit && sm_miss && max_end <= huff_lba && end - min_sm <= 380u;
        if (!huff_hit) {
            u32 first = one_shot ? min_sm : huff_lba;
            read_span_bounce(first, end - first);
            const void *bank = (const void *)(P1_HUFF_ADDR + ((huff_lba - first) << 11));
            zb_insert(ZB_KEY_HUFF | (u32)vid, bank, huff_sz, bit, pin_mask, bit);
        }
        if (!one_shot && sm_miss) {
            read_span_bounce(min_sm, max_end - min_sm);
        }
        if (sm_miss) {
            for (int i = 0; i < nf; i++) {
                u32 lba = lbas[i];
                if (!za_find(lba) && !zb_find(lba)) {
                    const u8 *src = (const u8 *)P1_HUFF_ADDR + ((lba - base_lba) << 11);
                    zb_insert(lba, src, szs[i], bit, pin_mask, bit);
                }
            }
        }
    }
}

/* --- Public API: track match load state & trigger Team Play R1 1-shot preloader --- */
static void ext8_on_load_state(s32 st, u8 round_num, u8 game_mode) {
    struct ext_ram_meta *ex = g_ext;
    if (st == 3 && round_num == 0u && g_preload_state != 1u) {
        g_preload_state = 1u;
        if (game_mode & 1u) {
            preload_team_8mb();
        } else {
            /* Single Play: pin P1 & P2 fighters */
            u16 p1_cid = *(volatile u16 *)0x8005ef8au;
            u16 p2_cid = *(volatile u16 *)0x8005f16au;
            u32 mask = 0u;
            if (p1_cid < 29u) mask |= (1u << p1_cid);
            if (p2_cid < 29u) mask |= (1u << p2_cid);
            ex->team_pin_mask = mask;
        }
        ex->cur_tag = 0u;
    } else if (st < 0 && g_preload_state == 1u) {
        g_preload_state = 2u;
    } else if (st >= 0 && st != 3) {
        g_preload_state = 0u;
        ex->team_pin_mask = 0u;
    }
}
