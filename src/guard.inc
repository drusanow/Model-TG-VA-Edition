| ============================================================================
| ===========================  CPU guard  ====================================
|
| See docs/CPU.md. Every block's render time is measured (prof_end) for the
| System page. With the guard ON, every track that has a lower rate runs at it
| all the time, whatever the load (gd_eco, set again every block):
|   DX, LXR, ACHORD and VA at 32 kHz - two thirds of the samples (VA: a third
|   of its 96 kHz window), made up to 48 kHz by resampling (dx.inc, eco_rs.c,
|   lxr.c, achord.c, va_synth.inc): the top end goes to ~14-16 kHz, the pitch
|   and lengths stay; PLAITS' 96 kHz engines (WSHP, FM, PD: mi_hok) at 48 kHz.
| No note is ever ended (the first guard ended the oldest new-machine note
| when slowing tracks was not enough: gd_mask stays 0 now). The stock
| machines, the Sampler, the VA drums and PLAITS' other engines (48 kHz
| already) are never touched.
|
| Device Config > CPU Guard turns it ON (every boot) or OFF (every track at
| full rate). Device Config > System: on CPU's line the tracks at a lower rate
| now (32K n), on PEAK's the guard's state (GUARD ON / OFF).
|
| Device Config > LXR Rate is here too: LXR at the LXR's own 44.14 kHz (the
| default, as its firmware: lxr.c) or at 48 kHz.
| ============================================================================

GD_FADE = 64                      | a muted note's fade, a sample (Q15): 512 samples, 10.7 ms

| gd_block(d0 = this block's load, percent): from prof_end, once a block,
| when the audio is done. Keeps d0, d2-d7/a2-a6.
gd_block:
    lea.l   %sp@(-20),%sp
    moveml  %d0/%d2-%d5,%sp@
    moveq   #0,%d2                | OFF: every track at full rate
.ifndef ECO_ALWAYS
    tstl    gd_on
    beqs    gb_set
.endif
    | ON (or the --eco-always test build): every track that can, at its lower
    | rate (a track that changes machine follows within the block)
    moveq   #0,%d4
1:  bsr     gb_slow
    tstl    %d0
    beqs    2f
    bset    %d4,%d2
2:  addql   #1,%d4
    moveq   #MAX_TRK,%d0
    cmpl    %d4,%d0
    bhis    1b
gb_set:
    movel   %d2,gd_eco
    moveml  %sp@,%d0/%d2-%d5
    lea.l   %sp@(20),%sp
    rts

| gb_slow(d4 = a track) -> d0 = 1 if it can run at 32 kHz (DX, LXR, ACHORD). Clobbers
| a0.
gb_slow:
    lea.l   trk_mach,%a0
    movel   %a0@(0,%d4:l:4),%d0
    cmpil   #DX_MACH,%d0
    beqs    1f
    cmpil   #LX_MACH,%d0
    beqs    1f
    cmpil   #AC_MACH,%d0
    beqs    1f
    cmpil   #VA_MACH,%d0
    beqs    1f
    cmpil   #MI_MACH,%d0
    beqs    2f
0:  moveq   #0,%d0
    rts
2:  lea.l   mi_eng,%a0            | PLAITS: only its 96 kHz engines (mi_hok)
    movel   %a0@(0,%d4:l:4),%d0
    bmis    0b                    | no engine yet
    lea.l   mi_hok,%a0
    tstb    %a0@(0,%d0:l)
    beqs    0b
1:  moveq   #1,%d0
    rts

| gd_neco -> d0 = the tracks at 32 kHz. Clobbers d1.
gd_neco:
    moveq   #0,%d0
    movel   gd_eco,%d1
1:  tstl    %d1
    beqs    2f
    addql   #1,%d0
    movel   %d1,%sp@-
    subql   #1,%d1
    andl    %sp@+,%d1             | (the lowest bit off)
    bras    1b
2:  rts

| gd_trig(a0 = the voice, d1 = the track): from voice_quiet. A new trig on a
| track the guard ended: its note plays again, from full level (it was
| silent). Clobbers d0/a1.
gd_trig:
    movel   gd_mask,%d0
    btst    %d1,%d0
    beqs    gt_out
    tstl    %a0@(0x34)
    bnes    gt_go
    tstl    %a0@(0x38)
    beqs    gt_out
gt_go:
    bclr    %d1,%d0
    movel   %d0,gd_mask
    movel   rs_silence,%d0        | (MUT's or a hand mute keep their fade)
    orl     mute_sil,%d0
    btst    %d1,%d0
    bnes    gt_out
    lea.l   gv_gain,%a1
    movel   #32768,%d0
    movel   %d0,%a1@(0,%d1:l:4)
gt_out:
    rts

| gd_text(a0 = the words, d0 = a number): "GUARD n" (a0 = gd_s_n) in sys_vbuf (up to 99999). Clobbers
| d0/d1/a0/a1.
gd_text:
    lea.l   sys_vbuf,%a1
gx_c:
    moveb   %a0@+,%a1@+
    bnes    gx_c
    subql   #1,%a1                | on the 0
    cmpil   #99999,%d0
    blss    gx_n
    movel   #99999,%d0
gx_n:
    movel   %d2,%sp@-
    movel   %d3,%sp@-
    lea.l   gd_pow,%a0            | 10000, 1000, 100, 10, 1
    moveq   #0,%d3                | a digit written yet
gx_d:
    movel   %a0@+,%d1
    movel   %d0,%d2
    divul   %d1,%d2               | this digit
    movel   %d2,%sp@-
    mulul   %d1,%d2
    subl    %d2,%d0
    movel   %sp@+,%d2
    orl     %d2,%d3
    moveq   #1,%d1
    cmpl    %a0@(-4),%d1
    beqs    gx_w                  | the last digit: always
    tstl    %d3
    beqs    gx_d                  | no leading zeros
gx_w:
    addil   #48,%d2
    moveb   %d2,%a1@+
    moveq   #1,%d1
    cmpl    %a0@(-4),%d1
    bnes    gx_d
    clrb    %a1@
    movel   %sp@+,%d3
    movel   %sp@+,%d2
    rts
gd_pow:       .long 10000, 1000, 100, 10, 1

| ---- Device Config > CPU Guard (OFF / ON) and LXR Rate (44.1K / 48K) --------
gd_lab:
    lea.l   gd_s_lab,%a1
    jmp     gm_lab
gd_val:
    lea.l   gd_on,%a0
    lea.l   gd_names,%a1
    jmp     gm_val
gd_rot:
    lea.l   gd_on,%a1
    bras    gd_rot2
lr_lab:
    lea.l   lr_s_lab,%a1
    jmp     gm_lab
lr_val:
    lea.l   lx_r48,%a0
    lea.l   lr_names,%a1
    jmp     gm_val
lr_rot:
    lea.l   lx_r48,%a1
| turn (closure, item, delta), a1 = the setting: right ON (1), left OFF (0),
| then redraw the menu (as qm_rot)
gd_rot2:
    movel   %sp@(12),%d0
    beqs    gr_out
    smi     %d1
    extbl   %d1
    addql   #1,%d1                | right: 1, left: 0
    movel   %d1,%a1@
    movea.l %sp@(4),%a0           | the closure -> its data -> the menu
    movea.l %a0@,%a0
    movel   %a0@,%d0
    beqs    gr_out
    addil   #0x38,%d0             | the menu's view
    movel   %d0,%sp@-
    jsr     0x40076082
    addql   #4,%sp
gr_out:
    rts

    .align 4
    .globl  lx_r48
gd_on:        .long 1             | the guard: ON at every boot
lx_r48:       .long 0             | LXR at 48 kHz (lxr.c): off at every boot
    .globl  gd_eco
gd_eco:       .long 0             | tracks at their lower rate (DX, LXR, ACHORD, VA, PLAITS)
gd_mask:      .long 0             | (tracks whose note the guard ended: none now)
gd_age:       .long 0,0,0,0,0,0   | blocks since each track's last trig (unused now)
gd_row:       .long gd_lab, gd_val, gd_rot, new_slot2_invoker
lr_row:       .long lr_lab, lr_val, lr_rot, new_slot2_invoker
gd_names:     .long gd_s_off, gd_s_on
lr_names:     .long lr_s_lxr, lr_s_48
gd_s_lab:     .asciz "CPU Guard"
gd_s_off:     .asciz "OFF"
gd_s_on:      .asciz "ON"
lr_s_lab:     .asciz "LXR Rate"
lr_s_lxr:     .asciz "44.1K"
lr_s_48:      .asciz "48K"
gd_s_n:       .asciz "GUARD ON"
gd_s_x:       .asciz "GUARD OFF"
gd_s_e:       .asciz "32K "
    .align 2
