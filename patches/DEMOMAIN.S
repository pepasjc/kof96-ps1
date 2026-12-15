/* Release 1.0, SLPS-00834. Each section names its destination in RAM. */
.set noreorder
.set noat

.section .p801DB574,"ax"
/* title_draw */
    jal 0x801DBCF0

.section .p801DB644,"ax"
/* title_dispatch */
    jal 0x801DCF24
