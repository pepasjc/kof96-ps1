/* Title menu extension appended to PROGRAM/DEMOMAIN.BIN at 0x801DBCF0
 * (DEMOMAIN shares the TEAMSEL overlay slot, which is 35 KB long).
 *
 * The title box gets two more rows: EX OPTIONS and ACHIEVEMENTS. Both open a
 * page drawn with the title's own 8x8 tile font, in the band below the logo
 * (the logo's Fighters fill blends over anything drawn above y=112).
 *
 * Hooks patched into DEMOMAIN by tools/build.py:
 *   - title_draw(): replaces the per-frame cursor draw call at 0x801db574,
 *     rebuilds the title box string (0x801dbce0 points at g_box), then draws
 *     the stock cursor.
 *   - title_dispatch(obj): replaces the confirm dispatch call at 0x801db644;
 *     cursor 4 and 5 open our pages, 0..3 go to the stock dispatch.
 * Pages are their own state functions; leaving one returns to the title
 * update with the cursor where it was and the attract timer restarted.
 */
#include <stdint.h>
#include "kof96_state.h"

typedef uint8_t  u8;
typedef uint16_t u16;
typedef uint32_t u32;

/* Resident flags in Region 1 (resolved from hooks.elf symbols at build time) */
extern u8 g_has_8mb;
extern u8 g_arcade_frames_off;
extern u8 g_bg_chars_off;

#define fn_title_frame    ((void (*)(void *))0x8001f640)
#define fn_tiles          ((void (*)(int, int, int, int, const u8 *))0x8001d310)
#define fn_sfx            ((void (*)(int, int))0x8002d870)
#define fn_title_cursor   ((void (*)(void))0x801db930)
#define fn_title_dispatch ((void (*)(void *))0x801db988)

#define STATE_FN        (*(volatile u32 *)0x801661c0u)
#define TITLE_UPDATE    0x801db55cu
#define TITLE_CURSOR    (*(volatile int16_t *)0x8016623cu)
#define PAD1            (*(volatile u16 *)0x8005769eu)
#define PAD2            (*(volatile u16 *)0x800576cau)

#define PAD_UP          0x0001u
#define PAD_DOWN        0x0002u
#define PAD_LEFT        0x0004u
#define PAD_RIGHT       0x0008u
#define PAD_CROSS       0x0010u
#define PAD_CIRCLE      0x0020u
#define PAD_TRIANGLE    0x0080u

#define SFX_MOVE        0xe634
#define SFX_CONFIRM     0xe636

#define ACH_MENU_PAGE
#include "kof96_ach_menu.h"

/* Box geometry. Title: 18x6 inside, x=80 y=112 (cursor tile x 12, y 15+n).
 * Pages: 32x7 inside, x=24 y=112, clear of the logo and the copyright line. */
#define TITLE_X 80
#define TITLE_W 18
#define TITLE_H 6
#define PAGE_X  24
#define PAGE_W  32
#define PAGE_H  7
#define BOX_Y   112

static char cv[PAGE_H][PAGE_W];
static u8 g_box[(PAGE_W + 3) * (PAGE_H + 2) + 1];
static u8 g_cursor;
static u8 g_debounce;

static void cv_clear(void) {
    for (int r = 0; r < PAGE_H; r++)
        for (int c = 0; c < PAGE_W; c++)
            cv[r][c] = ' ';
}

static void put(int r, int c, const char *s) {
    while (*s && c < PAGE_W)
        cv[r][c++] = *s++;
}

static void put_num(int r, int c, unsigned v, int digits) {
    char s[4];
    int n = 0;
    if (digits >= 3 || v >= 100) s[n++] = (char)('0' + v / 100 % 10);
    if (digits >= 2 || v >= 10) s[n++] = (char)('0' + v / 10 % 10);
    s[n++] = (char)('0' + v % 10);
    s[n] = 0;
    put(r, c, s);
}

/* Tile codes: the title's own letters where they exist, the full font
 * (ASCII + 0x30) for the rest. 0x36 is a black space tile. */
static u8 glyph(char ch) {
    static const char own[] = "GAMESTRDHOWPLYXI";
    if (ch == ' ') return 0x36;
    if (ch == '>') return 0x3f;  /* cursor arrow */
    if (ch == 'o') return 0x3b;  /* circle */
    if (ch == 'x') return 0x3e;  /* cross */
    for (int i = 0; own[i]; i++)
        if (own[i] == ch) return (u8)(0x40 + i);
    return (u8)(ch + 0x30);
}

/* text = 0: the frame with a black inside. text = 1: only the letters, every
 * other cell 0x2f, which the tile drawer skips without drawing. The full
 * font's digits and punctuation have transparent pixels, so the text goes on
 * top of a solid frame. */
#define SKIP 0x2f
static void build(int w, int h, int text) {
    u8 *p = g_box;
    *p++ = text ? SKIP : '2';
    for (int c = 0; c < w; c++) *p++ = text ? SKIP : '3';
    *p++ = text ? SKIP : '4';
    for (int r = 0; r < h; r++) {
        *p++ = 0xb1;
        *p++ = text ? SKIP : '5';
        for (int c = 0; c < w; c++) *p++ = !text ? 0x36 : cv[r][c] == ' ' ? SKIP : glyph(cv[r][c]);
        *p++ = text ? SKIP : '7';
    }
    *p++ = 0xb1;
    *p++ = text ? SKIP : '8';
    for (int c = 0; c < w; c++) *p++ = text ? SKIP : '9';
    *p++ = text ? SKIP : ':';
    *p = 0;
}

static u16 pad_edge(void) {
    if (g_debounce) {
        g_debounce--;
        return 0;
    }
    return (u16)(PAD1 | PAD2);
}

static void back_to_title(void *obj) {
    u8 *task = *(u8 **)((u8 *)obj + 0x30);
    *(u16 *)(task + 0x6c) = 0x4b0;  /* restart the attract timer */
    fn_sfx(0, SFX_CONFIRM);
    STATE_FN = TITLE_UPDATE;
}

static void page_frame(void *obj) {
    fn_title_frame(obj);
    build(PAGE_W, PAGE_H, 1);
    fn_tiles(3, 3, PAGE_X, BOX_Y, g_box);
    build(PAGE_W, PAGE_H, 0);
    fn_tiles(3, 3, PAGE_X, BOX_Y, g_box);
}

/* EX OPTIONS rows: 0 ARCADE FRAMES, 1 BG TEAMMATES, 2 ACH POPUPS, last EXIT. */
static void ex_page(void *obj) {
    int items = ACH_PRESENT ? 4 : 3;
    cv_clear();
    put(0, 1, "EX OPTIONS");
    put(0, 21, "BUILD");
    put(0, 27, "1.0.1");
    put(2, 3, "ARCADE FRAMES");
    put(2, 20, g_arcade_frames_off ? "OFF" : "ON");
    put(3, 3, "BG TEAMMATES");
    put(3, 20, g_bg_chars_off ? "OFF" : "ON");
    if (ACH_PRESENT) {
        put(4, 3, "ACH POPUPS");
        put(4, 20, ACH->silent ? "OFF" : "ON");
    }
    put(1 + items, 3, "EXIT");
    put(2 + g_cursor, 1, ">");
    put(6, 1, "RAM");
    put(6, 5, g_has_8mb ? "8MB FULL" : "2MB FULL");
    put(6, 18, "CDDA SEAMLESS");
    page_frame(obj);

    u16 pad = pad_edge();
    if (pad & (PAD_UP | PAD_DOWN)) {
        g_cursor = (u8)((g_cursor + ((pad & PAD_UP) ? items - 1 : 1)) % items);
        fn_sfx(0, SFX_MOVE);
        return;
    }
    if ((pad & (PAD_CROSS | PAD_TRIANGLE)) || (g_cursor == items - 1 && (pad & PAD_CIRCLE))) {
        back_to_title(obj);
        return;
    }
    if (!(pad & (PAD_LEFT | PAD_RIGHT | PAD_CIRCLE)))
        return;
    if (g_cursor == 0) {
        g_arcade_frames_off ^= 1u;
        /* A prefix cannot satisfy a later full-bank request. Mode
         * changes happen outside a match, before either slot is live. */
        *(volatile u16 *)(ST_SCALARS + 0x7cu) = 0xffff;
        *(volatile u16 *)0x8004bac4u = 0xffff;
        if (g_has_8mb) {
            g_ext->zb_cnt = 0;
            g_ext->zb_ptr = g_ext->zone_b_base;
        }
    } else if (g_cursor == 1) {
        g_bg_chars_off ^= 1u;
    } else {
        ACH->silent ^= 1;
    }
    fn_sfx(0, SFX_MOVE);
}

static const char *card_text(void) {
    if (ACH->card == 4) return "INVALID SAVE";
    if (ACH->card == 3) return "CHECK CARD IN SLOT 1";
    if (ACH->dirty) return "UNSAVED";
    if (ACH->card == 2) return "SAVED ON CARD 1";
    return "CARD SLOT 1";
}

static void ach_page(void *obj) {
    unsigned idx = ACH->page & 31, bits = ACH->bits, count = 0, points = 0;
    for (int i = 0; i < 32; i++)
        if (bits & (1u << i)) {
            count++;
            points += entries[i].pts;
        }
    cv_clear();
    put(0, 1, "ACHIEVEMENTS");
    put_num(0, 16, count, 1);
    put(0, count < 10 ? 17 : 18, "/32");
    put_num(0, 24, points, 1);
    put(0, points < 10 ? 25 : points < 100 ? 26 : 27, " PTS");
    put_num(2, 1, idx + 1, 2);
    put(2, 4, entries[idx].name);
    put(3, 4, entries[idx].goal);
    put(4, 4, (bits & (1u << idx)) ? "UNLOCKED" : "LOCKED");
    put_num(4, 22, (unsigned)entries[idx].pts, 1);
    put(4, entries[idx].pts < 10 ? 23 : entries[idx].pts < 100 ? 24 : 25, " PTS");
    put(5, 1, "LEFT RIGHT");
    put(5, 18, "o SAVE  x BACK");
    put(6, 1, card_text());
    page_frame(obj);

    u16 pad = pad_edge();
    if (pad & (PAD_CROSS | PAD_TRIANGLE)) {
        back_to_title(obj);
        return;
    }
    if (pad & PAD_CIRCLE)
        save_card();
    if (pad & (PAD_UP | PAD_LEFT | PAD_DOWN | PAD_RIGHT)) {
        ACH->page = (u8)((idx + ((pad & (PAD_LEFT | PAD_UP)) ? 31 : 1)) & 31);
        fn_sfx(0, SFX_MOVE);
    }
}


extern void psx_flush_cache(void);
#define BACKUP ((volatile u32 *)0x801fc400u)
#define MARK BACKUP[16]
/* DEMOMAIN is freshly loaded on return. Save the resident entry points
 * outside the overlay and switch both code and file addresses with IRQs off. */
static void swap_extra(int entering) {
    volatile u32 *a=(volatile u32 *)0x80011dc0u;
    const u32 *p=(const u32 *)0x801ddcf0u;
    u32 sr,off;
    __asm__ volatile("mfc0 %0,$12;nop" : "=r"(sr));
    off=sr&~1u;
    __asm__ volatile("mtc0 %0,$12;nop;nop;nop"::"r"(off):"memory");
    for(int i=0;i<15;i++) {
        if(entering) BACKUP[i]=a[i];
        a[i]=0;
    }
    while(*p) {
        volatile u32 *dst=(volatile u32 *)*p++;
        u32 n=*p++;
        const u32 *q=entering?p:p+n; p+=n*2;
        while(n--) *dst++ = *q++;
    }
    if (entering) MARK=0x45585452;
    else {
        for(int i=0;i<15;i++) a[i]=BACKUP[i];
        for(int i=0;i<0x18c0/4;i++) BACKUP[i]=0;
    }
    *(volatile u16 *)0x8004bac4u=0xffffu;
    psx_flush_cache();
    __asm__ volatile("mtc0 %0,$12;nop;nop;nop"::"r"(sr):"memory");
}
void __attribute__((section(".text.start")))
title_draw(void) {
    if (!ACH_PRESENT && MARK==0x45585452) swap_extra(0);
    static const char *const rows[TITLE_H] = {
        "GAME START", "DEMO GAME", "HOW TO PLAY", "EXTRA MODE", "EX OPTIONS", "ACHIEVEMENTS",
    };
    cv_clear();
    for (int r = 0; r < TITLE_H; r++)
        put(r, 2, rows[r]);
    if (ACH_PRESENT) {
        autosave(0);
        if (ACH->pending)
            put(5, 15, "NEW");
    }
    /* Same order as the pages: letters first, then the stock call at
     * 0x801db594 draws the frame from g_box. */
    build(TITLE_W, TITLE_H, 1);
    fn_tiles(3, 3, TITLE_X, BOX_Y, g_box);
    build(TITLE_W, TITLE_H, 0);
    fn_title_cursor();
}

void title_dispatch(void *obj) {
    int cursor = TITLE_CURSOR;
    if (cursor == 3) swap_extra(1);
    if (cursor == 4) {
        g_cursor = 0;
        g_debounce = 8;
        STATE_FN = (u32)ex_page;
        return;
    }
    if (cursor == 5 && ACH_PRESENT) {
        read_card_once();
        ACH->page = 0;
        ACH->pending = 0;
        g_debounce = 8;
        STATE_FN = (u32)ach_page;
        return;
    }
    if (cursor < 4)
        fn_title_dispatch(obj);
}
