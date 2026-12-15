/* Release 1.0, SLPS-00834. Each section names its destination in RAM. */
.set noreorder
.set noat

.section .p801DCAD8,"ax"
/* P1 grid */
    ori $v0,$zero,1

.section .p801DD134,"ax"
/* P2 grid */
    ori $v0,$zero,1

.section .p801E2294,"ax"
/* Portrait */
    ori $v0,$zero,1

.section .p801E2A9C,"ax"
/* Selection table */
    ori $v1,$zero,1

.section .p801E3738,"ax"
/* Unlock check */
    ori $v0,$zero,1

.section .p801DC414,"ax"
/* Skip the character timer */
    j 0x801DC4D0
    nop

.section .p801E05A4,"ax"
/* Keep the frame update and skip the order timer */
    addiu $sp,$sp,-24
    sw $ra,16($sp)
    jal 0x801E0BC4
    sw $a0,20($sp)
    lw $a0,20($sp)
    lw $ra,16($sp)
    j 0x801E0660
    addiu $sp,$sp,24
