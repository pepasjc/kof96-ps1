/* Release 1.0, SLPS-00834. Each section names its destination in RAM. */
.set noreorder
.set noat

.section .p801DCEDC,"ax"
/* ach_tick */
    jal 0x80011E00

.section .p801E396C,"ax"
/* ach_result */
    jal 0x80011E94
