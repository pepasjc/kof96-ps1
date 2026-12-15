/* Self-contained cosmetic & UI hooks compiled directly into dead SLPS_008.34
 * function bodies (orig_load_huff_pair 0x8001D520..0x8001D87C, orig_cd_read_file
 * 0x8001B200..0x8001B418, orig_cdda_play 0x80032EE8..0x80033078 — 0 external refs):
 *   - hook_resolve_huff_slot : resolve 2 MB fighter HUFF slot (including mirror match)
 *   - hook_stage_clut_upload : ST02 Mexico 5-round sunset -> indigo-night CLUT shift
 *   - hook_fighter_clut_load : ST02 fighter CLUT tint
 *   - hook_load_bg_teammates : EX OPTIONS BG TEAMMATES: ON/OFF loader gate
 *   - hook_bg_teammate_vis   : EX OPTIONS BG TEAMMATES: ON/OFF render gate
 */
#include <stdint.h>
#include "kof96_state.h"

typedef uint8_t  u8;
typedef uint16_t u16;
typedef uint32_t u32;
typedef int16_t  s16;

extern u8    g_bg_chars_off;
extern void *fn_memcpy(void *, const void *, u32);
extern int   fn_LoadImage(void *, const void *);
extern int   fn_DrawSync(int);
extern u32   fn_clut_tint_px(int);

#define HUFF_SLOT_ID ((volatile u8 *)0x8004bac4)

u32 hook_resolve_huff_slot(u32 huff_id, u32 obj) {
    u8 id = (u8)huff_id, s0 = HUFF_SLOT_ID[0], s1 = HUFF_SLOT_ID[1];
    if (id == 0x1eu) return 2u;
    if (s0 == id) return (s1 == id && obj == 0x8005f130u) ? 1u : 0u;
    return (s1 == id) ? 1u : 0x1eu;
}

void hook_load_bg_teammates(int p1_cid, int p2_cid) {
    if (g_bg_chars_off) return;
    ((void (*)(int, int))0x8001d8dcu)(p1_cid, p2_cid);
}

int hook_bg_teammate_vis(void *obj) {
    if (g_bg_chars_off) return -1;
    return ((int (*)(void *))0x8002a544u)(obj);
}

static void __attribute__((noinline)) set_clut_tint(const int8_t *p) {
    *(volatile int16_t *)0x801b0428u = p ? (int16_t)p[0] : 0;
    *(volatile int16_t *)0x801b03a8u = p ? (int16_t)p[1] : 0;
    *(volatile int16_t *)0x801b0358u = p ? (int16_t)p[2] : 0;
}

static const int8_t * __attribute__((noinline)) st02_tint_rec(void) {
    if ((*(volatile u8 *)0x8005ef04u & 0x0fu) != 2u) return 0;
    u32 rnd = *(volatile u8 *)0x80160280u & 7u;
    if (rnd > 5u) rnd = 5u;
    return (const int8_t *)0x8004c9e4u + rnd * 8u;
}

void hook_stage_clut_upload(int slot, int start_row, int cnt) {
    const int8_t *rec = st02_tint_rec();
    if (rec) set_clut_tint(rec);
    ((void (*)(int, int, int))(rec ? 0x80024bf4u : 0x800243b0u))(slot, start_row, cnt);
    if (rec) set_clut_tint(0);
}

void hook_fighter_clut_load(void *rect, const u16 *src) {
    const int8_t *rec = st02_tint_rec();
    int tint = (rec && (rec[3] | rec[4] | rec[5]));
    u16 buf[256];
    const u16 *out_p = src;
    if (tint) {
        fn_memcpy(buf, src, 512u);
        set_clut_tint(rec + 3);
        for (int i = 0; i < 256; i++) {
            u16 c = buf[i];
            if ((i & 15) && c) {
                u16 o = (u16)(fn_clut_tint_px((int16_t)c) | (c & 0x8000u));
                buf[i] = o ? o : 0x0421u;
            }
        }
        set_clut_tint(0);
        out_p = buf;
    }
    fn_LoadImage(rect, out_p);
    if (out_p != src) fn_DrawSync(0);
}
