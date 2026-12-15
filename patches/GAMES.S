/* Release 1.0, SLPS-00834. Each section names its destination in RAM. */
.set noreorder
.set noat

.section .p801C9220,"ax"
/* Keep the loaded fighter ID */
    nop

.section .p801C9228,"ax"
/* Keep the loaded fighter ID */
    nop

.section .p801C8B10,"ax"
/* hook_fighter_clut_load */
    jal 0x8001D520

.section .p801C8B3C,"ax"
/* hook_fighter_clut_load */
    jal 0x8001D520

.section .p801C91EC,"ax"
/* hook_stage_clut_upload */
    jal 0x8001D704

.section .p801C9248,"ax"
/* hook_stage_part2 */
    jal 0x801FB5CC

.section .p801C92F0,"ax"
/* hook_load_bg_teammates */
    jal 0x8001D7C4
