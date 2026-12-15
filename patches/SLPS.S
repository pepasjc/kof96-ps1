/* Release 1.0, SLPS-00834. Each section names its destination in RAM. */
.set noreorder
.set noat

.section .p8001B1D0,"ax"
/* hook_cd_read_file */
    j 0x801F88D8
    nop

.section .p8001D518,"ax"
/* hook_load_huff_pair */
    j 0x801F7B1C
    nop

.section .p8002D670,"ax"
/* hook_vab_cd_to_spu */
    j 0x801FB054
    nop

.section .p8002E438,"ax"
/* hook_bgm_round_restart */
    j 0x801FB8E8
    nop

.section .p8002E51C,"ax"
/* hook_load_vabs */
    j 0x801FA214
    nop

.section .p80032EE0,"ax"
/* hook_cdda_play */
    j 0x801FA514
    nop

.section .p800330F8,"ax"
/* hook_cdda_stop */
    j 0x801FB720
    nop

.section .p8004A324,"ax"
/* Fast memory copy */
    j 0x8002D678
    nop

.section .p8004F278,"ax"
/* Stack reservation */
    .word 0x8580

.section .p8003B484,"ax"
/* hook_spr_dec, load the table header in the delay slot */
    j 0x801F97E0
    lw $t0,0($a2)

.section .p8002DA20,"ax"
/* hook_bgm_stop_cmd */
    jal 0x801FBB10
    nop
    j 0x8002DA4C
    nop

.section .p80032D84,"ax"
/* cdda_loop_check */
    jal 0x8002E524
    addu $a1,$a3,$zero
    j 0x80032E20
    nop

.section .p8002A5BC,"ax"
/* hook_bg_teammate_vis */
    jal 0x8001D79C

.section .p8002A6DC,"ax"
/* hook_bg_teammate_vis */
    jal 0x8001D79C

.section .p8001DE34,"ax"
/* hook_resolve_huff_slot */
    jal 0x8001D648
    addu $a1,$s2,$zero
    nop

.section .p8001DE48,"ax"
/* Resolve the bank pointer and the 512-byte scratchpad slot */
    sltiu $v0,$v1,2
    beqz $v0,1f
    sll $s0,$s0,16
    sll $v0,$v1,2
    lui $s1,0x8008
    addu $s1,$s1,$v0
    lw $s1,0x796c($s1)
    sll $v0,$v1,9
    lui $s7,0x1f80
    or $s7,$s7,$v0
    addiu $s1,$s1,0x800
    addiu $s5,$s1,0x224
    nop
    nop
    nop
    nop
    1:

.section .p8001E4AC,"ax"
/* hook_resolve_huff_slot */
    jal 0x8001D648
    addu $a1,$s1,$zero
    nop

.section .p8001E4C0,"ax"
/* Resolve the bank pointer and the 512-byte scratchpad slot */
    sltiu $v0,$v1,2
    beqz $v0,1f
    sll $s0,$s5,24
    sll $v0,$v1,2
    lui $s3,0x8008
    addu $s3,$s3,$v0
    lw $s3,0x796c($s3)
    sll $v0,$v1,9
    lui $s4,0x1f80
    or $s4,$s4,$v0
    addiu $s3,$s3,0x800
    addiu $s2,$s3,0x224
    nop
    nop
    nop
    nop
    1:
