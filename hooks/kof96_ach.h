#pragma once
#include <stdint.h>
typedef struct {
    uint32_t bits, pending, saved;
    uint8_t mode, credit, active, perfects;
    uint8_t types, taunts, maxhits, super, toast, dirty, card, page;
    int16_t hp, enemy;
    uint32_t lastpc;
    uint8_t hit_super, took_damage, silent, current;
    uint32_t queue;
    uint8_t autosave;        /* 1 = the menus already tried to write the current unlocks */
    uint8_t attempted;       /* one attempt at the next round boundary */
} AchState;
#define ACH ((volatile AchState *)0x80011dc0u)
_Static_assert(sizeof(AchState)<=60, "achievement state overflow");

#define MC_OPEN ((int (*)(const char *,int))0x8004a484)
#define MC_SEEK ((int (*)(int,int,int))0x8004a494)
#define MC_READ ((int (*)(int,void *,int))0x8004a4a4)
#define MC_WRITE ((int (*)(int,void *,int))0x8004a4b4)
#define MC_CLOSE ((int (*)(int))0x8004a4c4)
static const char card_name[]="bu00:BISLPS-00834K96A";
