# PLAITS

*Plaits Edition only* (branch `main`; the VA Edition is on `va-machine`). This is a separate firmware build,
so the VA Edition stays as it is.

PLAITS is one machine with ten sound engines and four knobs. It is after
Mutable Instruments **Plaits**, Emilie Gillet's macro-oscillator module. It
sits after the drums on the machine page: the twelfth machine, index 11.

Each engine is a whole-number remake of the algorithm of the Plaits engine it
is named after; Plaits' code itself is not used. The Cycles' processor has no
floating point, and only a fraction of Plaits' memory. Some of the tables are
Plaits' own, computed from Plaits' formulas: the waveshapers, the wavefolder,
the FM ratios and the chords. See [Credits and licence](#credits-and-licence).

**Status: verified on the host only (see [Verification](#verification)).
Not yet tested on hardware: back up first.**

## Using it

Choose **PLAITS** on any track like any other machine. It needs no sample.
- **Pitch** and the trig's note are Plaits' FREQUENCY: note 60 is middle C.
- **Decay**, **Attack**, **Filter** and **Resonance** work as on the VA. The
  amp envelope plays the part of Plaits' low-pass gate.

The four machine knobs are Plaits' controls:

| knob | label | Plaits |
|---|---|---|
| **Color** | (per engine) | HARMONICS |
| **Shape** | (per engine) | TIMBRE |
| **Sweep** | (per engine) | MORPH |
| **Contour** | ENG | the engine, shown by name |

All four p-lock, slide, take LFOs and are saved. So the engine itself can
be p-locked per step, or swept by an LFO.

**Choosing the engine.** Turning Contour shows the engine selection screen:
- the engine's picture on the left, white on black;
- ten pips, one per engine, the selected one filled;
- the engine's name (WSHP, FM, SWRM, GRAN, PD, CHIP, NOIS, MODL, PART,
  STRG), centred
  under the pips, instead of a number.

It takes four clicks of the knob to move one engine, so you can land on
the one you want; turning back starts the count again, a fast turn moves
one engine, and it stops at either end. A p-lock or an LFO on Contour picks engines too: underneath it is still
0..127, about 13 values an engine.

**Older projects.** Before SWRM and MODL the eight engines took 16 values
each. Every Contour setting the knob made then (the middle of an engine's
16) still picks the same engine. A p-lock or LFO that sat near an edge
between two engines may now land on a neighbour, SWRM or MODL among them:
check patterns that sweep the engine.

**The machine page's picture follows the engine.** On the machine page,
PLAITS' picture is the selected track's engine:

| engine | picture |
|---|---|
| WSHP | a triangle folding inside a frame |
| FM | two operators: two rings joined by a diagonal line |
| SWRM | a swarm of short sawtooth teeth at different heights |
| GRAN | a cloud of grain squares rising diagonally |
| PD | a trapezoid wave: slanted edges, flat tops |
| CHIP | a square wave |
| NOIS | speckle thinning out to the right (filtered noise) |
| MODL | a mallet striking a bar on two supports, rings above it |
| PART | scattered dust |
| STRG | three strings from their pegs, the middle one plucked |

When the selected track is not a PLAITS, it shows PLAITS' own folded sine.

The other three knobs take that engine's names for HARMONICS, TIMBRE and
MORPH. Every name is kept to 9 characters and every short label to 4, short
of the stock ones, so none runs past its box (`build.py` checks this).

| Contour | engine | Color | Shape | Sweep |
|---|---|---|---|---|
| WSHP | waveshaping | **SHPE** Waveshape | **FOLD** Fold | **ASYM** Asymmetry (triangle to ramp) |
| FM | 2-op FM | **RATI** Ratio | **INDX** Mod Index | **FDBK** Feedback |
| SWRM | granular cloud | **SPRD** Spread (pitch) | **DENS** Density | **DUR** Duration (grain length) |
| GRAN | formants (grains) | **FRM2** Formant 2 (its ratio) | **FRMT** Formant | **WDTH** Width (grain shape) |
| PD | phase distortion | **RATI** Ratio | **DIST** Distort | **ASYM** Asymmetry |
| CHIP | chiptune arpeggio | **CHRD** Chord | **ARP** Arpeggio (pattern) | **SYNC** Sync (synced ratio) |
| NOIS | filtered noise | **TYPE** Filt Type (LP - BP - HP) | **CLK** Clock | **RESO** Resonance |
| MODL | modal resonator | **MATR** Material | **BRIG** Bright | **DEC** Decay |
| PART | particles (dust) | **SPRD** Spread | **DENS** Density | **RESO** Resonance |
| STRG | plucked string | **STIF** Stiffness (bridge / dispersion) | **BRIG** Bright | **DAMP** Damping |

The defaults are Color, Shape and Sweep at 64 and the WSHP engine. Each
engine starts from rest whenever it is selected.

### The engines

- **WSHP** (Plaits' waveshaping engine)
  - A triangle (MORP 0) that leans into a ramp (127).
  - It goes through one of Plaits' five waveshapers, blended (SHPE: inverse
    tan, inverse sin, linear, bump, double bump).
  - Then Plaits' wavefolder: FOLD sets how hard.
- **FM**
  - A sine carrier, phase-modulated by a sine at one of Plaits' quantized
    ratios (RATI: 0.5 to 8, with flat spots on the musical ratios).
  - INDX: the index, up to two cycles.
  - FDBK above the middle feeds the modulator back on itself (harsher).
    Below the middle, the carrier bends the modulator's frequency.
- **SWRM** (Plaits' granular cloud, its swarm engine)
  - Up to six grains, each a sawtooth under a smooth bell envelope, with a
    pitch of its own.
  - SPRD spreads their pitches at random about the note, up to +-24
    semitones. At 0 they are all on the note, in random phases: a chorus.
  - DENS: how often a grain starts, from about one a second to ~950.
  - DUR: how long each lasts, 10 ms to 1 s. Long grains at a high density
    overlap into a steady cloud.
  - Each trig starts a grain at once, so even a sparse cloud answers the
    sequencer.
- **GRAN** (Plaits' grain engine)
  - Two grainlets: a window at the note's pitch, filled with a sine at a
    formant.
  - FRMT sets the first formant, from note 24 to 108, whatever note is
    played: a vowel-like, talking tone.
  - FRM2 sets the second formant's ratio to it, -24 to +24 semitones. Below
    the middle it also lets the carrier bleed through.
  - WDTH shapes the window.
- **PD** (Plaits 1.2's phase distortion engine)
  - Casio CZ-style: a cosine whose phase is bent by a triangle at RATI's
    ratio, hard-synced to the note.
  - DIST: the amount.
  - ASYM: the triangle's and the phasor's asymmetry.
- **CHIP** (Plaits 1.2's chiptune engine, as Plaits plays it when
  triggered)
  - **Each trig plays the next note** of an arpeggio over one of Plaits'
    eleven chords (CHRD: OCT, 5, sus4, m, m7, m9, m11, 69, M9, M7, M).
  - ARP: Plaits' twelve patterns: up, down, up-down and random, over 1, 2
    or 4 octaves.
  - The voice is a square hard-synced to the note: SYNC sets its ratio,
    0.51x to 1x below the middle, then up to about 5x.
  - Before the first trig it plays the root.
- **NOIS** (Plaits' noise engine)
  - White noise, sampled and held at a clock: CLK, from a few Hz up to
    raw noise.
  - Then a resonant state-variable filter at the note's pitch. TYPE
    sweeps low-pass, band-pass, high-pass; RESO goes from Q 0.5 to 512.
  - Plaits' gain compensation keeps the level even.
- **MODL** (Plaits' modal resonator)
  - Eight resonant modes, each a decaying sine, **struck by each trig**.
  - MATR picks the material by its modes' tuning, blending in turn:
    a string (1, 2, 3 .. 8: harmonic), a bell (1, 2, 2.4, 3, 4 ..), a drum
    head (1, 1.59, 2.14, 2.30 ..) and a free bar, marimba-like (1, 2.76,
    5.40, 8.93 ..). In between, inharmonic metals.
  - BRIG: how hard the higher modes are struck, and how long they ring
    against the lowest. Low: a soft mallet, dark. High: a hard one, bright.
  - DEC: how long it rings, 50 ms to 8 s.
  - A new trig adds to what still rings, as a struck object does.
  - Modes above 12 kHz are left out.
- **PART** (Plaits' particle engine)
  - Random impulses (DENS: from a few a second to a crackle).
  - Each impulse rings one of three resonant band-passes. The band-pass is
    retuned at random about the note when struck (SPRD: up to +-48
    semitones).
  - RESO above the middle makes them ring (Q up to ~1000).
  - Then a low-pass at the note. Pitch it low for dark rumbles, high for
    rain.
- **STRG** (Plaits' string engine, one string)
  - A Karplus-Strong string struck on each trig by a short burst of noise.
  - BRIG: the strike's and the string's brightness.
  - DAMP: how long it rings. Above ~95% it rings forever.
  - STIF below 24% curves the bridge: a buzz, sitar-like.
  - STIF above 26% adds dispersion: stiffer, bell-like overtones.
  - Between those it is a clean string.
  - Lowest note: about 23 Hz.

### Differences from Plaits

- **One output.** Plaits' AUX output (the sub, the second variant of each
  engine) is not there.
- **Trigs, not a TRIG input.** CHIP steps its arpeggio, STRG and MODL are
  struck and SWRM starts a grain on every trig, as on a patched Plaits.
  GRAN, WSHP, FM, PD and NOIS run
  continuously and the amp envelope shapes them. NOIS's clock does not
  resync on a trig.
- **PART** has three filters to Plaits' six, a one-pole low-pass after
  them, no diffuser below the middle of RESO (Q 1.5 there), and its input
  gain is held to 16.
- **SWRM** has six grains to Plaits' eight, plain (not band-limited)
  sawtooths at 48 kHz, and a squared-triangle envelope.
- **MODL** has eight modes to Plaits' 24 (coupled-form sine oscillators,
  where Plaits uses band-passes). It is struck by trigs only: no dust
  excitation without a trig, no strike position.
- **STRG** has a one-pole damping filter, where Plaits has a two-pole. Its
  dispersion is a one-pole allpass, where Plaits uses a long allpass delay
  line.
- **Not included:** Plaits' other engines.
  - **VA**, the bass drum, snare and hi-hat: this firmware has its own.
  - **Wavetable:** its data alone is ~100 KB.
  - **Speech:** data and CPU.
  - **Additive, chords and six-op FM:** each is more CPU than a track can
    spend. Modal and swarm are here in smaller form (above).

## How it works

The code is in `src/plaits.inc`, the tables are from
`tools/gen_mi_tables.py` (`src/mi_tables.inc`) and the icons are from
`tools/gen_mi_icons.py`.

**Routing.** PLAITS takes exactly the drums' route ([DRUMS.md](DRUMS.md#how-it-works)):
- `sampler_pre` sends machines 7..11 to `va_pre`. For machine 11,
  `va_pre` stores the four dials (`mi_params`) and marks a new note
  (`dr_trig`).
  - The dials are the Sampler's ids, at trackData words +22..+28.
  - They are kept as the raw words, 0..32512, not 0..127. LFOs and slides
    move them smoothly.
- `sampler_render` calls `mi_fill(track, step, 11)`. It writes the same
  64-sample window, then the same tail.
- `mi_fill` turns the step into the note's phase increment, as the VA does.
  It picks the engine from Contour, value x 10 / 32768 (`mi_eidx`, kept in
  `mi_eng`) and clears the track's
  128-byte state when the engine changes. Then it jumps to the engine.

**Rates.** WSHP, FM, GRAN, PD and CHIP run at the render's 96 kHz. SWRM,
NOIS, MODL, PART and STRG run at 48 kHz, the rate the stock decimator brings every
render down to. They write each sample twice. That:
- halves their work;
- doubles their filters' coefficients, so the integer states keep their
  precision at low cutoffs (16-bit-plus fractions, rounded, held within
  range).

**DSP**, all integer:
- **Sines:** a 256-entry table with linear interpolation (better than -80
  dB).
- **Pitches:**
  - Absolute pitches (GRAN's formants, NOIS's clock, PART's density) come
    from a note-to-increment table, interpolated between semitones.
  - Ratios come from a 2^(n/12) table.
- **Filters:** Plaits' (stmlib's) state-variable filter, with g = tan(pi
  f / fs) from a short series.
- **STRG's tuning:**
  - The line is one period long, less the damping filter's phase delay at
    the note, worked out exactly each block (an arctangent).
  - The DC blocker's pole is close enough to 1 that its lead is a few
    cents.
  - It stays within about 6 cents of the note, 65 Hz to 523 Hz, at every
    setting.
- **SWRM's grains** are 20 bytes each in the track's state: phase,
  increment, envelope position and step (Q32, so a 1 s grain still moves),
  and the pitch ratio, which is applied to the note afresh each block. A
  grain is started when a random number falls under the density's chance
  (Q32 a sample), in the first free slot.
- **MODL's modes:**
  - Each is x += e y, y -= e x, e = 2 sin(pi f / fs) (a coupled-form
    oscillator: exactly in tune, and its amplitude stays put). e is Q18,
    from a series. x and y are Q21 at a strike, with headroom for the
    ellipse the form traces; the product drops y's low 10 bits.
  - Struck: each mode's y gets its share of the strike (1, b, b^2 ...,
    shared so they add up to the same level), then x and y are held to
    +-2^21.
  - The decay is a multiply each block (r = 1 - k, Q16, at full
    precision): k = 6036 x 2^(-88 DEC / 12) / 16384 (to -60 dB in 75 to
    12,000 blocks), times 1 + slope x the mode's index for the higher ones.
  - The four materials' ratios are a table (Q11, up to 32x), blended
    linearly by MATR.
  - Each mode runs its 32 samples in registers, adding into the window's
    first half; then the sum is spread to 96 kHz from the end.
- **STRG's delay line** is Pluck's (the Sampler's Karplus-Strong mode),
  8 KiB a track. A track cannot be both at once. Each one zeroes the line
  whenever the other has used it since.

**Level.** The render path peaks at half a stock machine's level. So after
the amp envelope `dr_punch` doubles PLAITS cleanly, held at full scale, as
it makes up the drums (without the drums' soft clip).

**Machine plumbing:** the sites in [DRUMS.md](DRUMS.md#how-it-works), widened
from 10 to 11:
- `MACH_MAX = 11` and `MI_MACH = 11`.
- The ParameterPageView list (12 longs).
- The descriptor hooks and lookups (machine+1 7..12 / raw 6..11).
- The LFO and Amp Decay gates.
- `mc_commit_hook`: defaults, `dr_defaults`' fourth row.
- `apply_names` set 6.
- The name table and icons (twelve entries).
- The machine page's second marker line (four markers).

**Labels.** `apply_names` set 6 fills `mi_swap` from `mi_labs` for one
engine. `mi_watch` keeps that the selected track's engine: it runs from
`led_hook` once per audio block, and relabels when the engine changes.
It also calls `mi_icon`, which points the machine page's picture for
PLAITS at that engine's: entry 11 of icon table B (0x40fe384c, +308, its
pixel pointer at +16). It writes only once `build_sampler_icons` has
rebuilt the table to twelve entries.

**Contour by name.** The page prints a value through the formatter at
+0x20 of the parameter's 100-byte UI record (0x40a71754 + id x 100); see
`an_done`.
- While set 6 is up, `mi_fmtswap` makes Contour's (id 0x4a) formatter
  `mi_eng_fmt`. That prints the engine's name the way the stock list
  formatters print theirs: `sprintf(buf, "%s", name)`.
- Every other set puts the stock formatter back. The same id is Chord's
  Contour and the Sampler's Resonance.
- While set 6 is up, Contour's function object (record +0x24..+0x30, the
  hook the knob screen draws its value through, as `fine_draw` does for
  Start/End) is `mi_draw`. The stock screen has already drawn the name on
  the left and five pips. `mi_draw` blacks out the picture slot (centre
  32, 19) and blits the engine's picture there with the machine page's
  routine (0x40071da4). It clears the five pips and draws ten (from x 72,
  5 apart, 4 wide, y 23..27). It draws the name in the big font, centred on x 96
  by its measured width. Other sets put the stock words back.
- `fine_hook` sends id 0x4a to `mi_eng_step`. On a PLAITS track the turn is
  counted (`mi_eacc`) and every four clicks (1,024) is one engine, landing
  on the middle of the next or previous engine's values ((2 e + 1) x
  1638).

**Space.** The blob grows to ~113 KB: seven of the filesystem's sixteen
16 KiB cache blocks, one more than the VA Edition. LFO 3 and 4's
per-pattern blocks ([LFO2.md](LFO2.md)) add 11.5 KB and take an eighth;
quantised mute, the alternative send effects ([SENDFX.md](SENDFX.md)) and
LFOs to MIDI CC ([LFOCC.md](LFOCC.md)) follow. The per-pattern blocks have
since moved to the sample region, so the blob is ~125 KB, with ~5.7 KB spare
after SWRM and MODL.
Eight blocks stay the filesystem's.

**CPU** (`tests/test_plaits.py`, `VA_TEST_VERBOSE=1`): the worst block of
`mi_fill` (instructions), against the VA's ~3,700 and the drums' ~6,000:

| engine | instructions a block |
|---|---|
| WSHP | ~3,850 |
| FM | ~3,880 |
| SWRM | ~6,000 (six grains playing; ~2,900 sparse) |
| GRAN | ~5,840 |
| PD | ~5,020 |
| CHIP | ~880 |
| NOIS | ~3,020 |
| MODL | ~5,220 (struck every block; ~5,000 ringing) |
| PART | ~6,830 |
| STRG | ~3,550 (plus ~2,000 once, zeroing its line) |

An idle PLAITS track costs what an idle stock track costs. 0.25 s after
silence the track is skipped until its next trig.

## Verification

Host-verified in `tests/test_plaits.py` (Unicorn ColdFire V4e).

- **WSHP:**
  - The fundamental is the note.
  - FOLD brightens it step by step.
  - SHPE changes the waveshaper.
  - ASYM adds even harmonics.
- **FM:**
  - Index 0 is a pure sine at the note: nothing else above -60 dB in the
    audio band.
  - INDX brightens it.
  - At ratio 2 every partial is a harmonic.
  - Feedback either way changes the sound.
- **SWRM:**
  - With no spread, the note is the fundamental and every grain's ratio is
    1.
  - SPRD gives many ratios, all within +-24 semitones.
  - DENS raises the energy over 20x.
  - A trig sounds a grain in the first block; at DUR 0 it is silent after
    10 ms, at the top it still sounds at 250 ms.
  - No DC.
- **GRAN:**
  - The note is the fundamental.
  - FRMT moves the spectrum's centroid by over 2x.
  - WDTH changes the grain.
  - It has no DC.
- **PD:**
  - Amount 0 is a pure cosine at the note.
  - DIST brightens it.
  - The note stays the fundamental when distorted.
- **CHIP:**
  - The arpeggio steps per trig as Plaits' arpeggiator does (up, down over
    two octaves, up-down, random never repeating).
  - The chord ratios are Plaits'.
  - The square is at the note.
- **NOIS:**
  - TYPE moves the energy from low to high.
  - A resonant band-pass peaks at the note.
  - A slow clock is smoother.
- **MODL:**
  - A string's modes: the note within 3 cents, the 2nd and 3rd harmonics
    within 5.
  - A bar's: partials at 1, 2.76 and 5.40 times the note (within 15 cents),
    and nothing at 2x.
  - In tune within 2 cents at 33, 131, 523 and 2093 Hz.
  - Struck at once. DEC 0 is down 60 dB within 0.1 s; at the top it is
    down only 7.5 dB after 1 s.
  - BRIG raises the centroid over 1.5x.
  - No trig, no sound. Struck every block, the states stay bounded.
  - Modes over 12 kHz are silent.
- **PART:**
  - Density raises the energy.
  - No DC.
  - A resonant setting rings at the note.
- **STRG:**
  - In tune within 20 cents (measured 6) at 65, 131, 262 and 523 Hz over
    five settings.
  - DAMP lengthens it, and at the top it rings on.
  - BRIG brightens it.
  - It zeroes its line after Pluck has used it, and marks Pluck to zero it
    again.
- **All:**
  - Output within full scale for random settings, pitches and trigs.
  - A new engine starts from rest.
  - CPU bounded (the table above).
- **Plumbing:**
  - `sampler_pre` routes machine 11 to `mi_params`, a Sampler voice and
    the dials.
  - The render calls `mi_fill` and then the tail.
  - The labels change per engine; every name is 9 characters or fewer and
    every short label 4. They go back to stock for other machines.
  - `mi_watch` relabels as the engine turns.
  - Contour's value prints the engine's name ("%s", the name for each of
    0..32767), and the stock formatter comes back for other machines.
  - Contour steps one engine per four clicks (turning back restarts the
    count, a fast turn is one engine), held at both ends; on
    Chord and the Sampler it is the stock step.
  - The defaults are written.
  - Level x2, clean, held.
  - The LFO and Amp Decay gates take machine 11.
  - The machine list, the names and the twelve icon entries.
  - The machine page's picture follows the selected track's engine, is
    PLAITS' own for other machines, and is left alone until the table is
    rebuilt.
- **Existing suites:** the VA, drums, LFO, generator and regression suites
  still pass, updated for twelve machines.

Needs hardware:

1. **Machine page.**
   - PLAITS is the twelfth machine, the fourth marker on the second line.
   - It shows its name, card and picture.
   - With a PLAITS track selected, the picture is its engine's (WSHP's
     frame, FM's operators...). Change the engine and come back: it
     follows.
2. **Parameter page.**
   - Turning Contour shows the engine's picture on the left (white on
     black), ten pips with the engine's filled, and its name centred.
   - Four clicks move one engine.
   - The other three labels change with it (if they only change on leaving
     and re-entering the page, tell us).
   - No name or label runs out of its box.
   - Chord's Contour and the Sampler's Resonance still show numbers.
3. **Each engine sounds as described.**
   - Pitch and notes tune it.
   - Decay shapes it.
   - The four knobs p-lock and take LFOs.
4. **CHIP:** each trig steps the arpeggio.
5. **STRG:**
   - Each trig plucks it, and it is in tune.
   - Switch a track from a Sampler in Pluck mode to PLAITS STRG and back:
     no noise burst from the other's leftovers.
6. **SWRM:** DENS low gives single grains on each trig; DENS and DUR up
   give a cloud. **MODL:** each trig strikes it; turn MATR from string to
   bar, and DEC from a click to a long ring.
7. **Older projects:** a pattern saved with PLAITS before this build keeps
   its engines.
8. **CPU page:** six PLAITS tracks on PART (the heaviest) with no dropouts.
   Then SWRM with DENS and DUR at the top, and MODL with fast trigs.
9. **Saving:** sample loading and project saving still work normally, with
   two fewer filesystem cache blocks.

## Credits and licence

PLAITS is after Mutable Instruments Plaits by Emilie Gillet
(https://github.com/pichenettes/eurorack/tree/master/plaits).
- **Its algorithms** are followed engine by engine.
- **Its tables:** `tools/gen_mi_tables.py` computes the waveshaper,
  wavefolder, FM-ratio and chord tables with Plaits' formulas.
- **ACHORD** (machine 15) is a port of Plaits' Chords engine
  (`chord_engine.cc`, `chord_bank.cc`, the string-machine and wavetable
  oscillators), with fifteen of Plaits' integrated wavetables copied into
  `tools/data/plaits_chord_waves.txt` (which carries this notice), and a
  floating-point transcription of the engine for the tests
  (`tests/plaits_chords_ref.py`). See [ACHORD.md](ACHORD.md).

Plaits is released under the MIT licence:

> Copyright 2016 Emilie Gillet.
>
> Permission is hereby granted, free of charge, to any person obtaining a copy
> of this software and associated documentation files (the "Software"), to deal
> in the Software without restriction, including without limitation the rights
> to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
> copies of the Software, and to permit persons to whom the Software is
> furnished to do so, subject to the following conditions:
>
> The above copyright notice and this permission notice shall be included in
> all copies or substantial portions of the Software.
>
> THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
> IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
> FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
> AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
> LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
> OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN
> THE SOFTWARE.

"Mutable Instruments" and "Plaits" are Emilie Gillet's. This firmware is
not made, supported or endorsed by Mutable Instruments, or by Elektron.
