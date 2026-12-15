/* Mode Select hooks appended to PROGRAM/GAMESEL.BIN at 0x801BF1A0.
 *
 * Mode Select keeps its stock six rows. EX OPTIONS and ACHIEVEMENTS live on the
 * title menu (hooks/kof96_exopt.c). These hooks only do achievement bookkeeping:
 *   - ex_modesel_draw_extra(cursor, table): clears the achievement session
 *     state, reads the card block once after boot, makes the card file or
 *     writes unlocks not yet saved, then draws the stock cursor.
 *   - ex_modesel_confirm(cursor): records the chosen mode for the achievement
 *     rules and keeps the stock OPTION dispatch for cursor 5.
 */
#include <stdint.h>

typedef uint8_t  u8;
typedef uint16_t u16;
typedef uint32_t u32;

#define fn_cursor_draw  ((void (*)(int, const u8 *))0x801bbea4)
#define STATE_FN        (*(volatile u32 *)0x801661c0u)
#define OPTION_INIT_FN  0x801bc4ccu  /* stock OPTION init */

#include "kof96_ach_menu.h"

void __attribute__((section(".text.start")))
ex_modesel_draw_extra(int cursor, const u8 *table) {
    if (ACH_PRESENT) {
        ACH->mode=0;
        ACH->active=0;
        ACH->toast=0;
        ACH->queue=0;
        read_card_once();
        autosave(1);
    }
    fn_cursor_draw(cursor, table);
}

int ex_modesel_confirm(int cursor) {
    if (ACH_PRESENT) {
        ACH->credit=1;
        ACH->mode=cursor==0?2:cursor==2?1:cursor==4?6:0;
        ACH->active=ACH->perfects=0;
    }
    if (cursor == 5) {
        STATE_FN = OPTION_INIT_FN;
        return 1;
    }
    return 0;
}
