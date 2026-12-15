/* Scratchpad DSM2 sprite decoder hook for KOF '96 PS1 Restored (SLPS_008.34).
 *
 * Hooked at 0x8003B484 (stock Huffman sprite decoder):
 *   $a0 = u8 *dst        (4-byte aligned output buffer in RAM, 0x801a3228+...)
 *   $a1 = const u16 *wh  (wh[0] = w_px multiple of 8, wh[1] = h rows)
 *   $a2 = const u16 *lut (0x1F800000 for P1, 0x1F800200 for P2, or RAM ptr for F1D/FOP/...)
 *   $a3 = const u8 *src  (2-byte aligned sprite bitstream pointer — stock pool or spill!)
 *
 * Dispatch on *(u32 *)$a2 (loaded in delay slot at 0x8003B488):
 *   - 0x324D5344 ("DSM2"): Scratchpad-Map DSM2 (KB=7, 11-bit deduped subtables, inline runs, u16 refill)
 *   - anything else      : Stock Huffman fallback at 0x8003B48C (F1D/FOP/FSL/FRK/F1E/Fxx_BK)
 *
 * Scratchpad layout for DSM2 slots ($a2 = 0x1F800000 or 0x1F800200):
 *   +0x000: u32 magic     ("DSM2")
 *   +0x004: u32 model_ptr (live RAM pointer to DSM2 model, 2 MB or 8 MB!)
 *   +0x010..+0x0FF: 240 B dedicated 0-wait row-above buffer rb[] (max fighter W = 96 B!)
 *   +0x100..+0x1FF: 256 B 0-wait context->table map[(P & 0xF0) | (U >> 4)] (256-B aligned!)
 *
 * R3000A performance highlights (zero load-delay hazards!):
 *   - 0 Main-RAM reads for context->table map[] (100% 0-wait Scratchpad!)
 *   - 0 Main-RAM reads for run lengths (8-bit run_len-1 embedded in bits 11..4 of LUT entry!)
 *   - 1 Main-RAM load per 16-bit refill (lhu LE halfword stream, 3 stall cycles hidden!)
 *   - 7-bit primary LUT (KB=7) + 1-step 11-bit subtables only (ZERO canonical loop!)
 */
        .set    noreorder
        .set    noat
        .section .text.sprdec, "ax"
        .globl  hook_spr_dec

hook_spr_dec:
        /* $t0 = *(u32 *)$a2 (loaded in branch delay slot at 0x8003B488) */
        lui     $t1, 0x324d
        ori     $t1, $t1, 0x5344        /* "DSM2" */
        beq     $t0, $t1, k96_dsm_entry
        lui     $t9, 0x8005             /* delay slot: stock 0x8003B484 instr 0 */
        j       0x8003b48c              /* Stock Huffman decoder */
        lw      $t9, 0x17a0($t9)        /* stock 0x8003B488 instr 1 */

k96_dsm_entry:
        lhu     $t3, 0($a1)             /* w_px */
        lh      $t4, 2($a1)             /* h */
        addiu   $sp, $sp, -8
        srl     $t3, $t3, 1             /* W = w_px >> 1 (multiple of 4, 4..96) */
        multu   $t4, $t3
        sw      $s0, 0($sp)
        sw      $s1, 4($sp)
        addiu   $s0, $a2, 0x10          /* $s0 = &rb[0] in 0-wait scratchpad */
        addiu   $s1, $a2, 0x100         /* $s1 = &sp_map[0] (256-B aligned!) */
        lw      $t9, 4($a2)             /* model_ptr */
        move    $a1, $a0                /* $a1 = dst */
        move    $a0, $a3                /* $a0 = src (2-byte aligned) */
        mflo    $t5                     /* nbytes = W * h */
        beqz    $t5, .Ldsm_ret
        addu    $t5, $a1, $t5           /* $t5 = dst_end */

        /* Init rb[0..W_aligned-1] = 0xFF */
        addu    $t6, $s0, $t3           /* $t6 = &rb[W] */
        addiu   $t7, $t3, 3
        andi    $t7, $t7, 0xfffc
        addu    $t7, $s0, $t7
        move    $t2, $s0
        addiu   $v1, $zero, -1
1:      sw      $v1, 0($t2)
        addiu   $t2, $t2, 4
        bne     $t2, $t7, 1b
        nop

        /* Load first 32 bitstream bits (two LE u16 halfwords, MSB-first!) into $t0 */
        lhu     $v0, 0($a0)
        lhu     $v1, 2($a0)
        lhu     $t8, 8($t9)             /* sub_off */
        addiu   $a0, $a0, 4
        sll     $v0, $v0, 16
        or      $t0, $v0, $v1           /* $t0 = 32-bit MSB-first bit buffer */
        addiu   $a3, $t9, 268           /* $a3 = lut_base (model + 12 + 256) */
        addu    $a2, $t8, $t9           /* $a2 = sub_base (model + sub_off) */
        ori     $t1, $zero, 16          /* c = 16 */
        ori     $t4, $zero, 0xff        /* P = 0xFF */
        move    $t2, $s0                /* rb_ptr = &rb[0] */
        b       .Ldsm_sym
        ori     $t3, $s1, 0xf0          /* $t3 = sp_map_base | (P & 0xF0) */

.Ldsm_esc:
        srl     $v0, $t0, 24
        sll     $t0, $t0, 8
        addiu   $t1, $t1, -8
        b       .Ldsm_got + 4
        sll     $v0, $v0, 4

.Ldsm_sym:
        lbu     $v0, 0($t2)             /* U = rb[col] (0-wait scratchpad) */
.Ldsm_sym1:
        srl     $t8, $t0, 24            /* load-delay slot for $v0: next 7 bits * 2 */
        srl     $v0, $v0, 4             /* U >> 4 */
        or      $v0, $v0, $t3           /* sp_map_base | (P & 0xF0) | (U >> 4) */
        lbu     $t7, 0($v0)             /* t = sp_map[ctx] (0-wait scratchpad!) */
        andi    $t8, $t8, 0xfe          /* load-delay slot for $t7: 7 bits * 2 */
        sll     $v0, $t7, 8             /* t * 256 */
        addu    $v0, $v0, $t8
        addu    $v0, $v0, $a3           /* lut_base + t*256 + bits7*2 */
        lh      $v0, 0($v0)             /* ONLY Main-RAM load per literal! */
        addiu   $a1, $a1, 1             /* hides Main-RAM stall cycle 1 */
        addiu   $t2, $t2, 1             /* hides Main-RAM stall cycle 2 */
.Ldsm_got:
        bltz    $v0, .Ldsm_special
        andi    $v1, $v0, 15            /* code length */
        srl     $t4, $v0, 4             /* literal byte P */
        sllv    $t0, $t0, $v1
        subu    $t1, $t1, $v1
        andi    $t3, $t4, 0xf0          /* P & 0xF0 */
        sb      $t4, -1($a1)
        sb      $t4, -1($t2)
        bltz    $t1, .Ldsm_refill
        or      $t3, $t3, $s1           /* $t3 = sp_map_base | (P & 0xF0) */
.Ldsm_chk:
        bne     $t2, $t6, .Ldsm_sym1
        lbu     $v0, 0($t2)
.Ldsm_row:
        bne     $a1, $t5, .Ldsm_sym
        move    $t2, $s0                /* wrap to &rb[0] in delay slot */

.Ldsm_ret:
        lw      $s0, 0($sp)
        lw      $s1, 4($sp)
        move    $v0, $zero
        jr      $ra
        addiu   $sp, $sp, 8

.Ldsm_refill:
        lhu     $v0, 0($a0)             /* single 16-bit Main-RAM load! */
        subu    $t9, $zero, $t1         /* hides stall cycle 1 */
        addiu   $a0, $a0, 2             /* hides stall cycle 2 */
        addiu   $t1, $t1, 16            /* hides stall cycle 3 */
        sllv    $v0, $v0, $t9
        bne     $t2, $t6, .Ldsm_sym
        or      $t0, $t0, $v0
        b       .Ldsm_row
        nop

.Ldsm_special:
        sll     $t9, $v0, 17
        bltz    $t9, .Ldsm_long         /* bit 14: code > 7 bits */
        sll     $t9, $v0, 19
        sllv    $t0, $t0, $v1
        bltz    $t9, .Ldsm_esc          /* bit 12: escape */
        subu    $t1, $t1, $v1
        srl     $t8, $v0, 4
        andi    $t8, $t8, 0xff
        addiu   $t8, $t8, 1             /* inline run length 1..256 (0 Main-RAM loads!) */
        addiu   $a1, $a1, -1
        addiu   $t2, $t2, -1
        andi    $at, $v0, 0x2000        /* 0 = copy from row above, else repeat P */
        beqz    $at, .Ldsm_seg
        nop
        sll     $t3, $t4, 8
        or      $t3, $t3, $t4
        sll     $v0, $t3, 16
        or      $t3, $t3, $v0

.Ldsm_seg:
        subu    $v1, $t6, $t2           /* room left in row */
        sltu    $v0, $t8, $v1
        beqz    $v0, 1f
        subu    $t9, $t8, $v1
        move    $v1, $t8
        move    $t9, $zero
1:      addu    $t7, $t2, $v1
        bnez    $at, .Ldsm_fill
        sltiu   $v0, $v1, 8
        bnez    $v0, 4f                 /* short copy (<8 B): direct byte loop */
        or      $v0, $a1, $t2
        andi    $v0, $v0, 3
        beqz    $v0, 2f                 /* already 4-byte aligned: fast lw/sw! */
        addiu   $v0, $t7, -3
        /* Align $t2/$a1 up to 4-byte boundary if ($a1 & 3) == ($t2 & 3) */
        xor     $v0, $a1, $t2
        andi    $v0, $v0, 3
        bnez    $v0, .Ldsm_copy_unaligned
        nop
10:     lbu     $t8, 0($t2)
        addiu   $t2, $t2, 1
        sb      $t8, 0($a1)
        andi    $v0, $t2, 3
        bnez    $v0, 10b
        addiu   $a1, $a1, 1
        addiu   $v0, $t7, -3
2:      lw      $t8, 0($t2)             /* 4-byte aligned copy: 1 lw (scratchpad) + 1 sw (RAM)! */
        addiu   $t2, $t2, 4
        addiu   $a1, $a1, 4
        sltu    $v1, $t2, $v0
        bnez    $v1, 2b
        sw      $t8, -4($a1)
        beq     $t2, $t7, 5f
        nop
4:      lbu     $t8, 0($t2)
        addiu   $t2, $t2, 1
        sb      $t8, 0($a1)
        bne     $t2, $t7, 4b
        addiu   $a1, $a1, 1
5:      b       .Ldsm_wrap
        lbu     $t4, -1($t2)            /* P = last byte copied */

.Ldsm_copy_unaligned:
        srl     $v0, $v1, 2
        sll     $v0, $v0, 2
        addu    $v0, $t2, $v0
20:     lwl     $t8, 3($t2)
        lwr     $t8, 0($t2)
        addiu   $t2, $t2, 4
        swl     $t8, 3($a1)
        swr     $t8, 0($a1)
        bne     $t2, $v0, 20b
        addiu   $a1, $a1, 4
        bne     $t2, $t7, 4b
        nop
        b       .Ldsm_wrap
        lbu     $t4, -1($t2)

.Ldsm_fill:
        bnez    $v0, 4f                 /* short fill (<8 B): direct byte loop */
        or      $v0, $a1, $t2
        andi    $v0, $v0, 3
        beqz    $v0, 2f                 /* already 4-byte aligned: fast sw! */
        addiu   $v0, $t7, -3
        xor     $v0, $a1, $t2
        andi    $v0, $v0, 3
        bnez    $v0, .Ldsm_fill_unaligned
        nop
10:     sb      $t4, 0($t2)
        addiu   $t2, $t2, 1
        sb      $t4, 0($a1)
        andi    $v0, $t2, 3
        bnez    $v0, 10b
        addiu   $a1, $a1, 1
        addiu   $v0, $t7, -3
2:      sw      $t3, 0($t2)             /* 4-byte aligned fill: 1 sw (scratchpad) + 1 sw (RAM)! */
        addiu   $t2, $t2, 4
        addiu   $a1, $a1, 4
        sltu    $v1, $t2, $v0
        bnez    $v1, 2b
        sw      $t3, -4($a1)
        beq     $t2, $t7, .Ldsm_wrap
        nop
4:      sb      $t4, 0($t2)
        addiu   $t2, $t2, 1
        sb      $t4, 0($a1)
        bne     $t2, $t7, 4b
        addiu   $a1, $a1, 1
        b       .Ldsm_wrap
        nop

.Ldsm_fill_unaligned:
        srl     $v0, $v1, 2
        sll     $v0, $v0, 2
        addu    $v0, $t2, $v0
20:     swl     $t3, 3($t2)
        swr     $t3, 0($t2)
        addiu   $t2, $t2, 4
        swl     $t3, 3($a1)
        swr     $t3, 0($a1)
        bne     $t2, $v0, 20b
        addiu   $a1, $a1, 4
        bne     $t2, $t7, 4b
        nop

.Ldsm_wrap:
        bne     $t2, $t6, 6f
        move    $t8, $t9
        beq     $a1, $t5, .Ldsm_ret
        move    $t2, $s0
6:      bnez    $t8, .Ldsm_seg
        nop
        andi    $t3, $t4, 0xf0
        bltz    $t1, .Ldsm_refill
        or      $t3, $t3, $s1
        b       .Ldsm_sym
        nop

.Ldsm_long:
        srl     $t8, $v0, 12
        andi    $t8, $t8, 3
        sll     $t9, $t0, 7             /* drop 7 primary bits */
        addiu   $t8, $t8, 28            /* 32 - b (b in 1..4) */
        srlv    $t9, $t9, $t8           /* idx = 0..(2^b - 1) */
        andi    $v0, $v0, 0xfff         /* j >> 1 */
        sll     $v0, $v0, 1             /* j */
        addu    $v0, $v0, $t9           /* j + idx */
        sll     $v0, $v0, 1             /* 2 * (j + idx) */
        addu    $v0, $v0, $a2           /* sub_base + 2*(j + idx) */
        lh      $v0, 0($v0)
        b       .Ldsm_got
        nop
