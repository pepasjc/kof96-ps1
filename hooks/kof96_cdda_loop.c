/* Seamless beat-exact CDDA music looping hook (linked into dead orig_cdda_play
 * slot at 0x80032EE8..0x80033078, 400 B in SLPS_008.34).
 *
 * Called from cdda_ready_cb (0x80032d84) with (trk, cur_lba):
 *   - When CDDA_LOOP_FLAG != 0 and g_cdda_loop_end[trk] != 0:
 *     jumps straight from TRACK_LBA[trk] + loop_end[trk] back to
 *     TRACK_LBA[trk] + loop_start[trk] (skipping trailing fade-out,
 *     2-3.5 s silence gap, AND intro on repeat!).
 *   - Debounces CdlPlay by 45 ticks (~0.6 s) so stray subchannel reports
 *     during real hardware/MiSTer CD-ROM seek never re-trigger CdlPlay!
 *   - Non-looping tracks (CDDA_LOOP_FLAG == 0, including Track 18 opening
 *     video sync and fanfares) use exact stock end/pause behavior.
 */
#include <stdint.h>
#include "cdda_loops_table.h"
#include "kof96_state.h"

typedef uint8_t  u8;
typedef uint16_t u16;
typedef uint32_t u32;

#define fn_CdIntToPos    ((void *(*)(int, void *))0x80043bc0)
#define fn_CdControl     ((int (*)(int, void *, void *))0x800439f0)
#define fn_CdControlB    ((int (*)(int, void *, void *))0x8004378c)

#define TRACK_LBA        ((volatile u32 *)0x8004e350u)
#define CDDA_CUR_LOC     ((void *)0x800518f0u)
#define CDDA_LOOP_FLAG   (*(volatile u8 *)0x800518fcu)
#define CDDA_POS_TMP     (*(volatile u32 *)0x80051904u)

/* Cooldown tick in the shared state block (kof96_state.h) */
#define g_loop_tick      (*(volatile u32 *)ST_LOOP_TICK)

void __attribute__((section(".text.start")))
cdda_loop_check(u32 trk, u32 cur_lba) {
    if (trk < 2u || trk >= 42u) return;

    u32 base = TRACK_LBA[trk];
    u8  loop = CDDA_LOOP_FLAG;
    u32 end_lba;
    u32 loop_lba = base;

    if (loop && g_cdda_loop_end[trk] != 0u) {
        end_lba  = base + (u32)g_cdda_loop_end[trk];
        loop_lba = base + (u32)g_cdda_loop_start[trk];
    } else {
        u32 margin = (trk == 0x12u) ? 0x177u : 0x96u;
        end_lba = TRACK_LBA[trk + 1u] - margin;
    }

    if (cur_lba < end_lba) {
        g_loop_tick = 0u;
        return;
    }

    /* NEVER spin-wait or call blocking CdControlB inside CdReadyCallback (CD-ROM IRQ)!
     * If CdControl returns 0 (main thread mid-command), return immediately and retry next report. */
    if (loop) {
        u32 now = CDDA_POS_TMP + 1u;
        u32 prev = g_loop_tick;
        if (prev != 0u && now >= prev && (now - prev) < 4u) return;
        void *loc = fn_CdIntToPos((int)loop_lba, CDDA_CUR_LOC);
        if (fn_CdControl(3 /* CdlPlay */, loc, 0)) {
            g_loop_tick = now;
        }
    } else {
        fn_CdControl(9 /* CdlPause */, 0, 0);
    }
}
