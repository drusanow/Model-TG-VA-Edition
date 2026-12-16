# CPU: the load, the guard and what was made cheaper

How to use the settings: [USER_GUIDE.md](USER_GUIDE.md#cpu-guard-and-lxr-rate).

## Where the time goes

The render is one interrupt a block: 32 samples, ~667 us. Every voice, the
send effects, the LFOs and the output stage run in it; the sequencer, the
screen, the buttons and USB get what is left. A block that takes more than
its time is late - a dropout - and everything outside the audio slows down
with it. `prof_end` (model_tg.s) measures each block's busy time against the
time between block starts (Device Config > System: CPU, PEAK, each track's
share).

The new machines cost about what a stock voice does **in instructions**
(Unicorn counts, `tests/test_*.py` with `VA_TEST_VERBOSE=1`): a stock voice
~7,600 a block, LXR 7,600-8,900, DX ~7,100, PLAITS 880-6,830, the VA drums
5,800-7,200, the send effects 2,500-8,700. The emulator does not count cache
misses, slow divides and multiplies or memory waits, and on the Cycles those
are where ours lose to the stock code: the stock voices keep their buffers
and tables in the processor's internal SRAM (one cycle); ours keep code and
tables in the SDRAM, through the caches, where several heavy machines and a
send effect evict each other's lines.

## The internal SRAM: stock CHORD's wavetables make room

The SRAM is 64 KiB at 0x80000000, one cycle, outside the caches (8 KiB each
for instructions and data on the MCF54415, with a DDR2 on an 8-bit bus
behind them). At boot (0x4000045c) the stock OS copies
0x4019b590..0x401a2a50 to 0x80000000 and zeroes up to 0x80008000, then copies
0x401a2a50..0x401aa140 to 0x80008000 and zeroes up to 0x80010000. A scan for
addresses into it finds no free run of more than ~1 KiB.

But 30,840 bytes of it are stock CHORD's 30 wavetables of 1,028 bytes:
0x80001c5c..0x800074b4 (22) and 0x8000cac0..0x8000eae0 (8). CHORD reaches
them only through the 32 pointers at 0x40118590, read by its update
0x400a8060 (found and proven by modded-cycles, notes/28, and run on a Cycles
there). So `boot_extra_hook` (phase1.s), right after the stock copy:

1. copies both ranges to `cht_base` (model_tg.s, 32 KiB under DX's, so
   `PCM_TOP` is 32 KiB lower) and moves every pointer into them;
2. copies in `.section .sram` (code, linked at 0x80001c60, up to 0x800074b0)
   and `.sramd` (tables, at 0x8000cac0, up to 0x8000eae0), whose load images
   follow the overlay in the image (build.py checks they fit).

In there now (`HOT` / `HOTD` in lxr.c, kept by gen_lxr.py): LXR's
`lxr_fill`, `svf_block`, `osc_block`, `osc_tune`, `trans_add`; ACHORD's
`ac_fill`, `dd_render`, `wt_render` - 21,856 of 22,608 bytes - and LXR's
per-sample `lx_soft` and `lx_tanh`, 5,136 of 8,224 bytes.

Proof in the emulator (Unicorn, the real images): the built boot hook leaves
the tables at `cht_base` byte for byte, no pointer into the old ranges, and
the sections in place; stock CHORD with the tables moved and the old SRAM
filled with junk is bit-identical to the stock OS (16 random sounds on 6
tracks) and never reads the old ranges; the other five stock machines too;
the LXR and ACHORD tests pass on the code where it now runs. The emulator
counts instructions, not memory time, so what it saves - instruction-cache
misses on the two heaviest engines, and their tables' data-cache lines - is
only measurable on a Cycles (Device Config > System).

What did not move: DX, VA, PLAITS and the drums are assembly in the resident
blob or the overlay; moving their loops needs them out of `.text` with
`jsr`/`jmp` between the two (a 16-bit `bsr` cannot reach the SRAM).

Earlier, to make ours touch less memory:

- **LXR's per-sample tables halved**: its filter's soft clip (2,049 entries)
  and tanh (513) are 16-bit (they were 32-bit): 5 KiB instead of 10 of data
  read every sample. Bit-exact. In the emulator it is ~1.7% more
  instructions (the 16-bit loads need more registers); on the Cycles, half
  the data cache lines.
- **LXR's filter coefficients cached**: the two divisions and the
  multiplications made from the cutoff and resonance each render segment are
  made only when the knob moves (`Svf.key`). Bit-exact. The rest of LXR's
  per-block divisions are two in its envelopes' slope curve, a block.

DX already reads the stock SRAM sine (DX.md), as LXR does.

## LXR Rate (Device Config)

`lx_r48` (lxr.c): LXR at 48 kHz instead of the LXR's 44.14 kHz plus the
resampling. The increments from 48 kHz, the filter's cutoffs from tables made
for 48 kHz (`lx_fg48`, `lx_flp2_48`, gen_lxr.py), and every step the
envelopes, the snap, the transient and the decimator take scaled by
44140 / 48000 - the same pitches and times. 6,000-7,300 instructions a block
instead of 7,600-8,900 (~18% less, `tests/test_guard.py` TRate). Kick, tom,
snare, clap and cymbal: pitch within 1.5%, envelopes within 0.6 dB (median).
The hats' sound is mostly the LXR's aliasing at its rate, so at 48 kHz they
come out 1.5-2.5 dB brighter. The default stays the LXR's rate.

## The CPU guard (guard.inc)

**Now: ON = every new machine at its lower rate, all the time; no note is
ever ended.** `gd_block`, from `prof_end` once a block, sets `gd_eco` to
every track `gb_slow` accepts - DX, LXR, ACHORD and VA at 32 kHz, PLAITS'
WSHP, FM and PD at 48 kHz - whatever the load, sounding or not (so a note
starts at the lower rate and never changes rate mid-note); a track that
changes machine follows within the block. OFF clears it: every track at full
rate. The stock machines, the Sampler, the VA drums (96 kHz, cheap, no lower
rate) and PLAITS' other engines (48 kHz already) are never touched. If the
load still goes past 100%, the audio drops out as on a stock Cycles.

The rates themselves (unchanged) are described below. Before this, the guard
waited for an overload (over 90% for 4 blocks), slowed the costliest track
one step every 12 blocks, brought tracks back to full rate when silent or
after a calm second, and, with none left to slow, ended the oldest
new-machine note (step 2, kept below for the record; the fade path in
amp_hook and voice_quiet is still there, unused). On the Cycles that ended
hundreds of notes on a full pattern, so the guard now trades the top end of
every new machine for whole notes.

1. **32 kHz** (`gd_eco`, a bit a track): every DX, LXR, ACHORD and VA track
   (before: of those sounding, the one that cost the most, `prof_trk`). LXR renders at 32 kHz
   (`RT_32` in lxr.c: increments from 32 kHz, the filter's 32 kHz tables
   `lx_fg32`/`lx_flp2_32` with the cutoff held under 14.4 kHz, the
   envelopes', the transient's and the decimator's steps x 44140 / 32000);
   DX renders 21 or 22 samples a block instead of 32 (`eco_n`, the
   increments x 1.5; its envelopes, LFO and pitch EG step once a block as
   always); ACHORD renders 21 or 22 too (the increments x 1.5, the ensemble's times
   two thirds as many samples), its interpolation folded into its output
   stage. All are made up to 48 kHz by linear interpolation (the
   cheapest: for DX much of what 32 kHz saves would go into a 4-point
   interpolation). Every rate goes through the same resampling - at 48 kHz a
   copy two samples late, as LXR always was - so a change of rate carries on
   from the same place in the sound: no click (`tests/test_guard.py`
   TRate32: the largest step between two samples around a change is no
   larger than in the second around it). Back at 48 kHz the frames run up to
   1.6% faster for a block or two until they fall on the samples again.
   Costs (Unicorn): LXR 7,600-8,900 -> 5,500-6,300 instructions a block
   (-28%), DX ~7,300 -> ~6,400 (-14%), ACHORD ~5,700 -> ~5,300 on the organ
   and ~9,300 -> ~7,100 on the wavetables (-7 to -25%: the voices' work
   shrinks, the block's own does not). A track returns
   to 48 kHz when it falls silent or is no longer DX, LXR or ACHORD, and one
   track every GD_CALM (1,500 blocks, 1 s) of load under GD_LO (70%) - an
   ACHORD track at its next trig (`ac_fill`: going back mid-note, the waves'
   edges show the resampling's change of spacing; going down is clean).
   **VA and PLAITS** fill the Sampler's 64-sample window at 96 kHz. VA at
   32 kHz renders `va_eco_n` samples (21 or 22) at three times the
   increments; `va_eco_out` (eco_rs.c) makes them the 64 by linear
   interpolation in exact thirds, one 32 kHz sample late, and `va_eco_keep`
   keeps where a 32 kHz block would start from, so either change carries on
   from the same place: 3,000-3,300 -> 1,760-1,860 instructions a block with
   both oscillators (-41 to -44%), 2,030 -> 1,430 with one (-30%). PLAITS'
   WSHP, FM and PD (`mi_hok`; nothing in them is tied to the rate but the
   note) render 32 samples at twice the increment, spread to 64 by
   `mi_half_out` (each pair the sample and its midpoint with the one before):
   ~3,900-5,100 -> ~2,450-3,050 (-37 to -40%). GRAN keeps its rate (its DC
   blocker and windows are per sample), CHIP too (it is cheaper than the
   spreading), and NOIS, SWRM, MODL, PART and STRG already run at 48 kHz.
   `tests/test_guard.py` TRateLow: pitch within 3 cents, level within 1-1.5
   dB (below 12 kHz), no click either way, cheaper; the other engines' output
   unchanged.
2. **Ending a note** (no longer done), only when no track was left to slow: of the
   new machines' tracks (trk_mach >= VA_MACH) that are sounding (not
   `sv_idle`, not faded by a mute), the one whose note started longest ago
   (`gd_age`, at least GD_AGE = 24 blocks): its bit in `gd_mask`. MUT's
   mechanism: `gd_mask` joins `mute_sil` in amp_hook's fade target (gv_gain,
   at GD_FADE = 64 a sample: 512 samples, 10.7 ms - MUT's own fade stays 64
   samples; the steps no longer overshoot) and in `voice_quiet`, which then
   calls the track idle - its parameters, fill, filter, effects and gains all
   skipped - until a trig (`gd_trig` clears the bit and opens the gain at
   once, the voice having been silent).

The first version ended notes on any single block over 90%, with a 1.3 ms
fade: on held DX chords, drones and cymbals that clicked, and often, as one
busy block is normal when notes start together.

The stock machines and the Sampler are never touched. It cannot help when
the load is the stock voices' or the effects' own. DX pays ~220 instructions
a block at 48 kHz for being ready to change rate (the copy two samples late).

Device Config > CPU Guard: ON (every boot) / OFF (every track at full
rate). Device Config > System: 32K n (tracks at a lower rate now) on CPU's
line, GUARD ON / GUARD OFF on PEAK's.

`tests/test_guard.py`: ON sets every slowable track at once whatever the load,
silent ones too, PLAITS' 96 kHz engines only, follows a change of machine,
never ends a note, OFF restores full rate; the (unused) slow
fade without a jump, the idle and the return on a trig, MUT's fade kept; the
two rows, the System page; LXR Rate; 32 kHz's pitch, length, level, cost,
and no click either way, for LXR's presets and DX voices (a sine, FM with
feedback, a fixed-frequency operator).

## Still to measure on a Cycles

The emulator cannot say how much of a track's real time is cache misses. The
System page's track shares can: the same pattern with LXR Rate at 44.1K and
48K, and PEAK with the guard OFF and ON.
