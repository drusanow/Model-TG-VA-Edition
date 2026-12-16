# ACHORD

*Plaits Edition.* Machine 14 (the fifteenth): **Plaits' chord engine**, a
divide-down organ / string machine that turns into wavetable chords, played
in keys, scales and progressions. The sound is a fixed-point port of Mutable
Instruments Plaits' Chords model (Plaits is Copyright 2016 Emilie Gillet,
MIT; the notice is in [PLAITS.md](PLAITS.md) and
`tools/data/plaits_chord_waves.txt`). The harmony layer (keys, progressions,
USER steps, the settings page) is this project's own. Code (MIT):
`src/achord/achord.c`, glue `src/achord_glue.inc`, tables
`tools/gen_achord.py` (with Plaits' fifteen chord waves from
`tools/data/plaits_chord_waves.txt`), icons `tools/gen_achord_icons.py`. How
to play it: [USER_GUIDE.md](USER_GUIDE.md#achord).

It replaces the first ACHORD (two detuned VA oscillators a note), which cost
too much and sounded too plain. The settings block kept its layout: a
pattern saved with the first ACHORD loads; its VOICING, BASS, CHORUS, OSC2 INT
and PWM RATE are ignored.

## The sound

As Plaits' `ChordEngine`: the chord's four notes go to **five voices**
(`ChordBank::ComputeChordInversion`: one note is always fading from its place
to the octave above it), each voice a **divide-down oscillator** and a
**wavetable oscillator**.

- **Divide-down** (`StringSynthOscillator`). One phase counter, eight
  segments a cycle, gives band-limited saws at 8', 4', 2' and 1' and squares
  from them; a registration (Plaits' eight, `ac_reg`) mixes them. Within a
  segment the sum is a straight line, so a sample costs one multiply; the
  jumps get Plaits' polyBLEP (this sample + d t^2/2, the next - d (1-t)^2/2).
  High notes drop an octave and move the registration up, as Plaits does.
  Each voice's segment tables are cached and rebuilt only when its pitch or
  the registration changes. Fades out by 6 kHz (`4 - 32 f`).
- **Wavetable** (`WavetableOscillator`). Plaits' fifteen chord waves (from
  its integrated wavetables), two crossfaded by Sweep into one table
  (`bp[129]`, each point its value and the step to the next). Like Plaits,
  the table is the wave's integral, read and differentiated, so it is
  band-limited; Plaits' two one-pole low-passes follow it while the note is
  under 48000/128 x the table. The inner loop is assembly: 22 instructions a
  sample, 34 with the filters.
- Plaits' tuning: the divide-down x 0.998, the wavetable x 1.004 more (a
  slight beating between the two halves of the crossfade).
- **MORPH** (Sweep) and **TIMBRE** (Shape) are smoothed by a quarter a block
  (Plaits: 0.1 a 12-sample block).
- Then this project's own: a square **SUB** an octave under the lowest
  voice, **DRIVE** (x 0.5 to x 2.2), **GRIT** (bits off, samples held), the
  **ensemble** (Color), a soft knee and x 1.45 (peak 32,666, no limiter).
- **Ensemble** (Color). One line of 512 samples (kept twice, so reads never
  wrap), two taps 5.3 ms back moved the opposite way by a slow triangle (0.63
  Hz, +-0.8 to +-3.5 ms with Color) and a fast one (6.1 Hz, +-0.05 ms), the
  wet share growing with Color: a string machine's ensemble. Mono, as the
  machine's output. 0 is dry and costs nothing.
- **Drift.** The four notes sit a few cents apart (-3, +2, -1, +4 cents x
  DRIFT / 5) and wander slowly within +-1.5 cents x DRIFT.

**Fidelity**: `tests/test_achord.py` (`TPlaits`) runs a floating-point
transcription of Plaits' engine (`tests/plaits_chords_ref.py`) from ACHORD's
own phases and compares sample for sample: 28 to 51 dB SNR over the organ,
the crossfade and the wavetables, low notes and high (the remaining error is
mostly sub-cent tuning).

## The dials

| dial | Plaits | does |
|---|---|---|
| Color (ENSM) | - | the ensemble: 0 dry, then deeper and wetter |
| Shape (INVR) | TIMBRE | the inversion: the notes move up one at a time, crossfaded, from two octaves under the note (0) to three over it (127) |
| Sweep (WAVE) | MORPH | 0 .. ~59 the divide-down registrations (bright saws and squares, organ stops, then a square), then, voice by voice, the wavetables (60 .. 127) |
| Contour (CHRD) | chord | FREE: Plaits' eleven chords (OCT, 5TH, SUS4, MIN, MIN7, MIN9, MIN11, 6/9, MAJ9, MAJ7, MAJ); in a key, its size |

## The chords

`ac_chord`: from the note (the track's step, rounded to its note with
`ac_semi`; the cents past it kept as a fine tuning) and the settings. Four
notes always (in cents; a note twice is moved one cent up, as Plaits' 5TH
and OCT).

- **FREE** (SCALE at FREE, PROG off): the note is the root, Contour Plaits'
  chord (`free_cents`).
- **In a key**: the scale (`scales`: major, minor, dorian, mixolydian,
  harmonic minor, phrygian, lydian) and a degree; the chord is stacked from
  the scale's own notes (`key_types`, four scale steps: triad + octave, 7th,
  9th, add9, sus2, sus4, 6th, power), so its quality is the key's (ii is
  minor, vii diminished, V of harmonic minor a dominant 7th). The degree
  comes from the note: SNAP (the note down into the scale) or DEGREES (a
  semitone a degree, from middle C as I).
- **Progressions** (PROG): sixteen of four chords (`progs`, each with the mode
  it is in when SCALE is FREE) or USER, up to eight degrees from the settings.
  ADVANCE TRIG: the next chord a trig, back to the first when a trig falls on
  the pattern's first step (the sequencer's step counter 0x40a78840, which
  holds the next step: model_tg.s / mutesolo.inc). 1, 2, 4 BARS: the chord of
  the step's bar (16, 32, 64 steps a chord). The note transposes the
  progression.
- Shape then voices the chord (Plaits' inversion), so there is no separate
  voicing setting.

STRUM delays each note's move to its new pitch by 3 blocks (2 ms) a step,
low to high. The chord is made again on a trig, or when the note, Contour or
any setting changes.

The fine tuning was fixed with this engine: the step's cents past its note
used to be divided at 8 bits, which put notes under middle C out of tune (by
up to a semitone at the bottom of the range); both are now scaled to 2^20
first (exact to 0.05 cent).

## The settings

24 bytes a track in each kit's LFO 3/4 block (`lfo2.inc`: `AC_OFF` = 364, the
block now 508 bytes; `L34_KITS` 0xC000), each value stored + 1 so a cleared
block is the defaults. Rows: KEY, SCALE, NOTES, PROG, ADVANCE, USER 1-8,
STRUM, SUB, DRIFT, DRIVE, GRIT (bytes 13, 14, 17, 19 and 20, the first
ACHORD's, are kept and unused). They go where the kit goes: copied with it,
cleared with a track's sound (`l34_snd_reset`) and a new kit (`lcc_kclr`),
and saved in the kit's MIDI CC file (`lfocc.inc`): 384 bytes now (CC, LXR's
edits, ACHORD's), 48 with none of them, and the 240-byte files written before
ACHORD still load (each file is checked by its hash over its own length).

The page: SETTINGS + PRESET opens mm_open's page of kind MM_LXR (LXR's voice
menu's), whose handlers (`lx_m_*`) pass an ACHORD track's events to `ac_m_*`.
Contour's value names the chord or size (`ac_cfmt`, installed for label set 9
by `mi_fmtswap`).

## CPU

`tests/test_achord.py` (`VA_TEST_VERBOSE=1`), instructions a block (a stock
voice ~7,600):

- the organ (Sweep under ~40): ~3,800 (Shape 0) to ~6,300 (Shape 127, every
  voice high);
- the crossfade and wavetables (Sweep 60 .. 127): ~5,600 to ~8,300;
- the ensemble: + ~1,400; SUB and GRIT: + ~700;
- the worst, everything on: ~10,500.

The first ACHORD cost 5,700 to 9,400. An idle track costs nothing (the amp
stage's idle skip).

## 32 kHz (the CPU Guard)

With the CPU Guard ON (`gd_eco`, guard.inc) the track renders at 32 kHz all
the time: 21 or 22 samples a block (`eco_n`, eco_rs.c, the resampling state DX
uses), the increments x 1.5, the ensemble's times two thirds as many samples.
The samples are made up to the block's 32 frames linearly in the same pass as
the output stage (at 48 kHz: the samples two late, so a change of rate
carries on in time). With the guard turned OFF it goes back to 48 kHz at its
next trig. It saves most where the voices cost most: ~9,300 -> ~7,100 on the
wavetables, ~5,700 -> ~5,300 on the organ.

## Tests

`tests/test_achord.py`: Plaits' eleven chords on their root; the key's chords
under SNAP and DEGREES, the sizes, the scales; progressions a trig and with
the pattern (TRIG back to the top, 1 BAR), transposed, minor, USER and its
default; the inversion against Plaits' `ComputeChordInversion` (pitches and
levels of the five voices) and its range; the sound sample for sample against
the Plaits model; the notes in the spectrum; no audible aliasing on high
notes; the dials, Sweep's waves, the ensemble, SUB, DRIVE and GRIT; level and
bounds with random settings; the strum; tracks apart; the settings page (rows,
values, put back, it fits, the chord in its title); the settings saved,
loaded, an older file, copied and cleared; the playing kit's settings; the
page's labels, Contour's names, the dispatch, SETTINGS + PRESET; the cost and
the 32 kHz rate.
