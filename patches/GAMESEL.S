/* Release 1.0, SLPS-00834. Each section names its destination in RAM. */
.set noreorder
.set noat

.section .p801BBF20,"ax"
/* ex_modesel_draw_extra */
    jal 0x801BF1A0

.section .p801BC038,"ax"
/* ex_modesel_draw_extra */
    jal 0x801BF1A0

.section .p801BC2E0,"ax"
/* ex_modesel_confirm, branch to 0x801BC328 when handled */
    lb $a0,0x7d($s1)
    jal 0x801BF66C
    nop
    bnez $v0,.+0x3c
    nop
    nop
    nop
