/* DEFLATE, CD audio and stage hooks. The resident allocation ends at
 * 0x801FC240. InflateSm occupies the next 448 bytes before shared state.
 */
#include "inflate.h"
#include "kof96_diag.h"
#include "kof96_state.h"

#define SCRATCHPAD_ADDR 0x1F800000u

/* SDK / game functions for CDDA & stage hooks (linked via build.py symbols for direct jal) */
extern int   fn_CdPosToInt(const void *);
extern void *fn_CdIntToPos(int, void *);
extern int   fn_CdControlB(int, void *, void *);
extern int   fn_CdSync(int, void *);
extern void *fn_CdReadyCallback(void *);
extern void  fn_spu_cd_init(int, int, int);
extern void  fn_cdda_set_vol(int);
extern void  fn_cdda_pause_raw(void);
extern void  fn_cdda_reset_vars(void);
extern void  fn_stage_load_orig(int, int);
extern void *fn_memcpy(void *, const void *, u32);
extern void  fn_bgm_cmd(int, int);
extern void  fn_bgm_start(int);

#define TRACK_LBA       ((volatile u32 *)0x8004e350)
struct cdda_regs {
    u8  cur_loc[4];  /* 0x800518f0 */
    u8  num_tracks;  /* 0x800518f4 */
    u8  pad5[3];
    u8  cur_track;   /* 0x800518f8 */
    u8  pad9[3];
    u8  loop_flag;   /* 0x800518fc */
    u8  padd[3];
    u32 pos_off;     /* 0x80051900 */
    u32 pos_tmp;     /* 0x80051904 */
};
#define CDDA            ((volatile struct cdda_regs *)0x800518f0u)
#define CDDA_NUM_TRACKS (CDDA->num_tracks)
#define CDDA_CUR_TRACK  (CDDA->cur_track)
#define CDDA_LOOP_FLAG  (CDDA->loop_flag)
#define CDDA_POS_OFF    (CDDA->pos_off)
#define CDDA_POS_TMP    (CDDA->pos_tmp)
#define CDDA_ELAPSED    (*(volatile u32 *)0x8005f89c)
#define CDDA_VOL        (*(volatile short *)0x80087980)
#define BGM_CUR_ID      (*(volatile short *)0x801607c8)
#define ROUND_NUM       (*(volatile u8 *)0x80160280)
#define GAME_MODE       (*(volatile u8 *)0x80087968)

extern u8 g_has_8mb;

/* State in the shared block (kof96_state.h, zeroed at boot) */
#define g_saved_lba      (*(volatile u32 *)ST_SAVED_LBA)
#define g_saved_track    (*(volatile u8 *)ST_SAVED_TRACK)
#define g_last_stage_p2  (*(volatile u8 *)ST_LAST_STAGE_P2)
#define g_stage_p2_valid (*(volatile u8 *)ST_STAGE_P2_VALID)

const u8 *in_more(const u8 *p) {
    return p + 0x10000u;
}

static void load_ldtabs(void) {
    fn_memcpy((void *)(SCRATCHPAD_ADDR + 0x280u), inflate_ldtabs, 59u * 4u);
}

int k96_inflate_mem(u8 *dst, const u8 *src) {
    u32 sp_save[256];
    u16 lsym[288];
    u16 lsub[640];

    fn_memcpy(sp_save, (const void *)SCRATCHPAD_ADDR, 1024u);
    load_ldtabs();

    Tabs tb;
    tb.lfast = (u16 *)(SCRATCHPAD_ADDR + 0x000u);
    tb.dfast = (u16 *)(SCRATCHPAD_ADDR + 0x200u);
    tb.lsym  = lsym;
    tb.lsub  = lsub;
    tb.lfb   = 8;
    tb.dfb   = 6;

    int res = inflate(dst, src, src + 0x100000u, &tb);

    fn_memcpy((void *)SCRATCHPAD_ADDR, sp_save, 1024u);
    return res;
}

u32 k96_unpack_k96z(u8 *dst) {
    u32 raw_size  = *(const u32 *)(dst + 4);
    u32 comp_size = *(const u32 *)(dst + 8);
    u32 slack     = *(const u16 *)(dst + 12);
    if (slack > 256u) slack = 256u;

    u8 saved_slack[256];
    u8 *out_end = dst + raw_size;
    fn_memcpy(saved_slack, out_end, slack);

    u8 *in_dst = (u8 *)(((u32)(dst + raw_size + slack - comp_size)) & ~3u);
    const u8 *in_src = dst + 16;
    if (in_dst > in_src && in_dst < in_src + comp_size) {
        for (u32 i = comp_size; i > 0; i--) in_dst[i - 1] = in_src[i - 1];
    } else {
        fn_memcpy(in_dst, in_src, comp_size);
    }

    k96_inflate_mem(dst, in_dst);

    fn_memcpy(out_end, saved_slack, slack);
    return raw_size;
}

/* --- Continuous CDDA Hooks --- */
static void cd_cmd_wait(int cmd, void *arg) {
    while (!fn_CdControlB(cmd, arg, 0)) {}
}

/* Stage themes come in pairs of ONE song: the odd track is the full song (with intro) that
 * stock plays on Round 1, the even track is a later section of the same recording (no
 * intro) that stock switches to on Round 2+. Audio cross-correlation of the disc matches
 * e.g. track 12 = track 11 from 48.0 s, 26 = 25 from 50.7 s. Pairs: 3/4..13/14, 19/20..27/28.
 * (Not two soundtracks: there is no AST/OST choice on this disc.) */
static int is_stage_track(u8 a) {
    return (a >= 3u && a <= 14u) || (a >= 19u && a <= 28u);
}

static void save_stage_pos(u8 trk) {
    if (is_stage_track(trk) && trk < CDDA_NUM_TRACKS) {
        u32 cur_lba = (u32)fn_CdPosToInt((const void *)0x800518f0);
        if (cur_lba >= TRACK_LBA[trk] && cur_lba < TRACK_LBA[trk + 1]) {
            g_saved_track = trk;
            g_saved_lba   = cur_lba;
        }
    }
}

void hook_cdda_stop(void) {
    u8 trk = CDDA_CUR_TRACK;
    if (trk == 0) return;

    /* Disarm CdReadyCallback FIRST so cdda_ready_cb can never race with CDDA_CUR_TRACK=0
     * or an in-flight CdSync on real PS1 / PSIO hardware! */
    BC(0x10, trk);
    fn_CdReadyCallback(0);
    save_stage_pos(trk);

    CDDA_CUR_TRACK = 0;
    CDDA_LOOP_FLAG = 0;
    CDDA_ELAPSED = CDDA_POS_OFF = CDDA_POS_TMP = 0;

    BC(0x11, trk);
    fn_CdSync(0, 0);
    BC(0x12, trk);
    cd_cmd_wait(9 /* CdlPause */, 0);
    BC(0x13, trk);
}

void hook_bgm_stop_cmd(void) {
    if (ROUND_NUM != 0 && is_stage_track(CDDA_CUR_TRACK)) return;
    /* Disarm CdReadyCallback FIRST so 75 Hz CDDA IRQ (cdda_ready_cb) can never fire
     * mid-CdSync / mid-CdlPause inside fn_cdda_pause_raw() or stay armed after
     * fn_cdda_reset_vars() clears CDDA_CUR_TRACK = 0 (real PS1 / PSIO deadlock!). */
    fn_CdReadyCallback(0);
    save_stage_pos(CDDA_CUR_TRACK);
    CDDA_CUR_TRACK = 0;
    CDDA_LOOP_FLAG = 0;
    fn_cdda_pause_raw();
    fn_cdda_reset_vars(); /* ALWAYS restores CDDA_NUM_TRACKS = 41 */
    BGM_CUR_ID = 0;
}

int hook_cdda_play(int track_arg, int loop_arg) {
    u8 trk  = (u8)(track_arg & 0xff);
    u8 loop = (u8)(loop_arg & 0xff);
    u8 mode_byte = 5;
    u8 loc[4];

    /* On Round 2+, keep playing the active or saved stage track without switching/restarting */
    if (ROUND_NUM != 0 && is_stage_track(trk)) {
        u8 ref = is_stage_track(CDDA_CUR_TRACK) ? CDDA_CUR_TRACK : g_saved_track;
        if (is_stage_track(ref) && (((u32)(ref - 1u) ^ (u32)(trk - 1u)) <= 1u)) trk = ref;
    } else {
        g_saved_track = 0;
        g_saved_lba   = 0;
    }

    if (CDDA_CUR_TRACK == trk) return 0;

    hook_cdda_stop();
    if (trk < 2 || trk >= CDDA_NUM_TRACKS) return -1;

    CDDA_CUR_TRACK = trk;
    CDDA_LOOP_FLAG = loop;
    CDDA_ELAPSED = CDDA_POS_OFF = CDDA_POS_TMP = 0;
    *(volatile u32 *)ST_LOOP_TICK = 0; /* clear cdda_loop_check cooldown on track start/resume */

    BC(0x60, trk);
    fn_CdReadyCallback((void *)0x80032cb0);
    fn_spu_cd_init(0, 0, 1);
    fn_cdda_set_vol(CDDA_VOL);
    cd_cmd_wait(0x0e /* CdlSetmode */, &mode_byte);

    u32 play_lba = TRACK_LBA[trk];
    if (ROUND_NUM != 0 && is_stage_track(trk) && g_saved_track == trk &&
        g_saved_lba > play_lba && g_saved_lba + 225 < TRACK_LBA[trk + 1]) {
        play_lba = g_saved_lba;
    }

    BC(0x61, play_lba);
    fn_CdIntToPos((int)play_lba, loc);
    if (trk == 0x12) {
        cd_cmd_wait(2 /* CdlSetloc */, loc);
        cd_cmd_wait(0x16 /* CdlSeekP */, 0);
        fn_CdSync(0, 0);
        cd_cmd_wait(3 /* CdlPlay */, 0);
    } else {
        cd_cmd_wait(3 /* CdlPlay */, loc);
    }
    BC(0x62, trk);
    return 0;
}

void hook_bgm_round_restart(int bgm_id) {
    if ((GAME_MODE & 1u) == 0 && ROUND_NUM != 0) {
        if (is_stage_track(CDDA_CUR_TRACK)) return;
        fn_bgm_cmd(0, 0x10);
        fn_bgm_start((short)bgm_id);
    }
}

void hook_stage_part2(int stage, int part) {
    if (part == 2) {
        /* Only skip STxxTIM.BIN VRAM reload when fn_load_screen skipped the VS screen
         * (8 MB R2+ or 2 MB Single Play R2+). In 2 MB Team Play R2+, the VS/NOW LOADING
         * screen overwrites VRAM pages 0x1D..0x1F (e.g. Esaka passing cars), so we MUST
         * reload part 2 to restore animated stage sprites cleanly. */
        if (ROUND_NUM != 0 && (g_has_8mb || (GAME_MODE & 1u) == 0) &&
            g_stage_p2_valid && g_last_stage_p2 == (u8)stage) return;
        g_last_stage_p2  = (u8)stage;
        g_stage_p2_valid = 1;
    } else {
        g_stage_p2_valid = 0;
    }
    BC(0x70, (stage << 8) | part);
    fn_stage_load_orig(stage, part);
    BC(0x71, (stage << 8) | part);
}
