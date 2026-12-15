/* Freeze diagnostic for real hardware (PSIO): when the game stops calling VSync() for
 * ~8 s, a VSync IRQ callback paints the interrupted main thread's registers and the
 * hook breadcrumbs as hex text over the top of the screen, so one photo says where
 * it hung.
 *
 *   line 1: EPC  RA   SP          (main thread, from the current BIOS TCB)
 *   line 2: BC   ARG  CDSTAT ISTAT (last hook breadcrumb + its arg, CD status reg, I_STAT)
 *   line 3: LDST BAR  TRK/RND IMASK
 *
 * Installed through libetc VSyncCallbacks(7, ...) (channel 7, the game's own callback
 * is untouched); liveness comes from the VSync() entry patch (kof96_boot.S vsync_wrap).
 */
#include <stdint.h>

typedef uint8_t  u8;
typedef uint16_t u16;
typedef uint32_t u32;

#define fn_VSyncCallbacks ((int (*)(int, void (*)(void)))0x80042a84)

#define GP0     (*(volatile u32 *)0x1f801810)
#define GP1     (*(volatile u32 *)0x1f801814)
#define GPUSTAT (*(volatile u32 *)0x1f801814)
#define CDSTAT  (*(volatile u8  *)0x1f801800)
#define I_STAT  (*(volatile u32 *)0x1f801070)
#define I_MASK  (*(volatile u32 *)0x1f801074)

#define LOAD_ST   (*(volatile u32 *)0x80087960)
#define LOAD_BAR  (*(volatile u32 *)0x8017993c)
#define CDDA_TRK  (*(volatile u8  *)0x800518f8)
#define ROUND_NUM (*(volatile u8  *)0x80160280)

volatile u32 g_bc;          /* breadcrumb id (see kof96_hooks.c BC()) */
volatile u32 g_bc_arg;
volatile u32 g_vs_calls;    /* bumped by vsync_wrap on every VSync() call */
static u32 g_wd_last, g_wd_idle;

/* 3x5 hex font, rows top->bottom, 3 bits per row (bit2 = left) */
static const u16 font[16] = {
    0x7B6F, 0x2C97, 0x73E7, 0x73CF, 0x5BC9, 0x79CF, 0x79EF, 0x7292,
    0x7BEF, 0x7BCF, 0x2BED, 0x6BAE, 0x7927, 0x6B6E, 0x79E7, 0x79E4,
};

static int gpu_wait(void) {
    for (int i = 0; i < 100000; i++)
        if (GPUSTAT & (1u << 26)) return 1;
    return 0;
}

static void gp0(u32 w) { gpu_wait(); GP0 = w; }

static void rect(int x, int y, int w, int h, u32 rgb) {
    gp0(0x60000000u | rgb);
    GP0 = ((u32)y << 16) | (u32)x;
    GP0 = ((u32)h << 16) | (u32)w;
}

static void hex8(int x, int y, u32 v) {
    for (int d = 7; d >= 0; d--, x += 12) {
        u16 g = font[(v >> (d * 4)) & 15];
        for (int r = 0; r < 5; r++)
            for (int c = 0; c < 3; c++)
                if (g & (1u << (14 - r * 3 - c))) rect(x + c * 3, y + r * 3, 3, 3, 0xffffff);
    }
}

static void wd_draw(void) {
    u32 *tcb = *(u32 **)(*(u32 *)0x80000108);   /* PCB -> current TCB */
    u32 epc = tcb[0x88 / 4], ra = tcb[(0x08 + 31 * 4) / 4], sp = tcb[(0x08 + 29 * 4) / 4];
    GP1 = 0x01000000u;                        /* reset command FIFO */
    GP1 = 0x04000000u;                        /* DMA off */
    GP1 = 0x05000000u;                        /* display start (0,0) */
    GP1 = 0x03000000u;                        /* display on */
    gp0(0xE1000400u);                         /* draw to displayed area allowed */
    gp0(0xE3000000u);                         /* clip top-left 0,0 */
    gp0(0xE4000000u | (239u << 10) | 1023u);  /* clip bottom-right */
    gp0(0xE5000000u);                         /* offset 0 */
    gp0(0xE6000000u);
    rect(0, 0, 320, 64, 0x600000);            /* dark blue (GP0 colour is 0xBBGGRR) */
    hex8(4, 4, epc);  hex8(108, 4, ra);  hex8(212, 4, sp);
    hex8(4, 24, g_bc); hex8(108, 24, g_bc_arg);
    hex8(212, 24, ((u32)CDSTAT << 24) | (I_STAT & 0xffffffu));
    hex8(4, 44, LOAD_ST); hex8(108, 44, LOAD_BAR);
    hex8(212, 44, ((u32)CDDA_TRK << 24) | ((u32)ROUND_NUM << 16) | (I_MASK & 0xffffu));
}

static void wd_vsync(void) {
    u32 c = g_vs_calls;
    if (c != g_wd_last) { g_wd_last = c; g_wd_idle = 0; return; }
    if (++g_wd_idle < 480) return;            /* ~8 s without a VSync() call */
    if ((g_wd_idle & 31) == 0) wd_draw();
}

void diag_install(void) {
    fn_VSyncCallbacks(7, wd_vsync);
}
