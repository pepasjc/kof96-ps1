/* Boot trampoline & PSX helpers for KOF '96 Restored (SLPS_008.34).
 * Linked in .text.start at the start of the resident image (0x801F7A80).
 */
    .set noreorder
    .section .text.start, "ax"
    .globl kof96_boot_finish
    .globl psx_flush_cache

kof96_boot_finish:
    /* 1. Zero the loader stub + span table in SLPS_008.34 (0x8004f2c0..0x8004f400; this is
     *    .data that libetc later uses as its jmp_buf + interrupt stack, so it must be zero),
     *    then the hook state block STATE_LO..STATE_HI (kof96_state.h / tools/build.py). */
    li      $t0, 0x8004f2c0
    li      $t1, 0x8004f400
1:
    sw      $zero, 0($t0)
    addiu   $t0, $t0, 4
    bne     $t0, $t1, 1b
    nop
    li      $t0, STATE_LO
    li      $t1, STATE_HI
2:
    sw      $zero, 0($t0)
    addiu   $t0, $t0, 4
    bne     $t0, $t1, 2b
    nop

    /* 2. Run kof96_init() (safe 2 MB vs 8 MB hardware RAM probe) */
    addiu   $sp, $sp, -24
    sw      $ra, 20($sp)
    jal     kof96_init
    nop
    lw      $ra, 20($sp)
    addiu   $sp, $sp, 24
    nop

    /* 3. Jump to original PS-EXE entry point (pc0 = 0x8003b9b8) */
    j       0x8003b9b8
    nop

/* VSync() entry (0x800427dc) is patched to `j vsync_wrap; nop`: count the call for the
 * freeze watchdog (kof96_diag.c), replay the two replaced instructions, resume. */
#ifdef KOF96_DIAG
    .globl vsync_wrap
vsync_wrap:
    lui     $v0, %hi(g_vs_calls)
    lw      $v1, %lo(g_vs_calls)($v0)
    nop
    addiu   $v1, $v1, 1
    sw      $v1, %lo(g_vs_calls)($v0)
    lui     $v0, 0x8005
    j       0x800427e4
    lw      $v0, -3448($v0)
#endif

/* void psx_flush_cache(void) — BIOS A(44h) FlushCache, interrupts off.
 * The BIOS routine builds its jump target in k0 and does `jr k0`; the BIOS interrupt
 * handler returns through k0, so an IRQ between the two leaves `jr k0` jumping to itself
 * (MiSTer probe: PC 0xBFC01938/0xBFC0193C forever, k0 = EPC = 0xBFC01938). SR.IEc is
 * cleared for the call (FlushCache restores the SR it was entered with) and put back after. */
psx_flush_cache:
    addiu   $sp, $sp, -24
    mfc0    $t0, $12
    sw      $ra, 20($sp)            /* mfc0 load delay */
    sw      $t0, 16($sp)
    srl     $t2, $t0, 1
    sll     $t2, $t2, 1
    mtc0    $t2, $12
    jal     0x800000A0
    ori     $t1, $zero, 0x44
    lw      $t0, 16($sp)
    lw      $ra, 20($sp)
    mtc0    $t0, $12
    jr      $ra
    addiu   $sp, $sp, 24
