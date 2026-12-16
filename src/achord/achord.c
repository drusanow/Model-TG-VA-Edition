/*
 * ACHORD: machine 14 of the Model-TG Plaits Edition - Mutable Instruments Plaits' Chords engine, a divide-down
 * organ/string machine and a wavetable chord, played in keys and progressions.
 *
 * Copyright (C) 2026 the Model-TG Plaits Edition contributors
 * SPDX-License-Identifier: MIT
 *
 * The sound is a fixed-point port of Plaits' chord engine: ChordEngine (plaits/dsp/engine/chord_engine.cc), ChordBank
 * (plaits/dsp/chords/chord_bank.cc), StringSynthOscillator and WavetableOscillator (plaits/dsp/oscillator/), with
 * fifteen of Plaits' integrated wavetables (plaits/resources.cc: tools/data/plaits_chord_waves.txt). Plaits is
 * Copyright 2016 Emilie Gillet, MIT; the notice is in docs/PLAITS.md and tools/data/plaits_chord_waves.txt.
 *
 * Built with src/lxr/lxr.c into src/lxr/lxr_gen.s (tools/gen_lxr.py), which includes this file at its end; it uses
 * nothing of lxr.c's but its types and the OVL and HOT section macros. Its own tables: tools/gen_achord.py.
 *
 * THE SOUND (Plaits' Chords). Five voices play a chord of four notes; each voice is a divide-down oscillator (one phase
 * counter gives band-limited saws at 8', 4', 2' and 1', and squares from them, mixed by a registration) and a
 * wavetable oscillator (a wave of fifteen, crossfaded, read from its integral and differentiated: band-limited).
 *   Color   ENSM  the ensemble: 0 dry, then a string machine's chorus, deeper and wetter (two moving delay taps)
 *   Shape   INVR  Plaits' TIMBRE: the chord's inversion and transposition - the notes move up one at a time,
 *                 crossfaded, from two octaves under the note (0) to three over it (127)
 *   Sweep   WAVE  Plaits' MORPH: the divide-down registrations (0: saws and squares with their high harmonics, through
 *                 saw stacks to a square at about 59), then, voice by voice, the wavetables (60 .. 127)
 *   Contour CHRD  the chord: Plaits' eleven (FREE: OCT, 5TH, SUS4, MIN ... MAJ) or, in a key, its size
 * Pitch and the keyboard give the note; the track's amp stage (Attack, Decay) shapes the level, as every machine's.
 *
 * THE CHORDS. The track's settings (SETTINGS + PRESET, ac_menu_*; a block of AC_SET bytes in each pattern's kit,
 * saved with the pattern): KEY and SCALE (FREE: the note is the chord's root and Contour its type, as on Plaits; or a
 * scale, and every chord is built of its notes); NOTES (SNAP: the note snapped into the scale picks the chord on it;
 * DEGREES: each semitone up is the next chord of the key, so the pads play I, ii, iii ...); PROG (off, sixteen
 * progressions, or USER, the eight steps below it) and ADVANCE (a chord a trig, or a bar, two or four, with the
 * pattern); STRUM; SUB; DRIFT; DRIVE; GRIT. (Settings 13, 14, 17, 19 and 20 were the first ACHORD's VOICING, BASS,
 * CHORUS, OSC2 INT and PWM RATE: kept in the block, no longer used.)
 *
 * Contract: ac_params(track, trackData, settings) once a block, then ac_fill(track, step, machine), which writes 64
 * values at sampler_buf+32 (96 kHz, each 48 kHz sample twice, a sample << 15) and reads and clears dr_trig[track].
 */
typedef signed char s8;
#include "../achord/achord_tables.h"

#define AC_SET 24                               /* a track's settings: each stored + 1, 0 = the default */
enum { S_KEY, S_SCALE, S_NOTES, S_PROG, S_ADV, S_U0, S_U7 = S_U0 + 7, S_VOICE, S_BASS, S_STRUM, S_SUB, S_CHORUS,
       S_DRIFT, S_INT, S_PWM, S_DRIVE, S_GRIT, N_S };
/* each setting's largest value and its default */
static const u8 s_max[N_S] __attribute__((section(".lxr_ro"), aligned(4))) = {
	11, 7, 1, 17, 3, 7, 7, 7, 7, 7, 7, 7, 7, 4, 2, 10, 10, 3, 10, 5, 10, 10, 10};
static const u8 s_def[N_S] __attribute__((section(".lxr_ro"), aligned(4))) = {
	0, 0, 0, 0, 0, 0, 4, 5, 3, 7, 7, 7, 7, 0, 0, 0, 0, 1, 3, 0, 3, 3, 0};

static inline s32 setv(const u8 *set, s32 i)
{
	s32 v;
	if (!set || !set[i])
		return s_def[i];
	v = set[i] - 1;
	return v > s_max[i] ? s_def[i] : v;
}

/* ---- the harmony ---------------------------------------------------------------------------------------------- */
static const u8 scales[7][7] __attribute__((section(".lxr_ro"), aligned(4))) = {
	{0, 2, 4, 5, 7, 9, 11}, {0, 2, 3, 5, 7, 8, 10}, {0, 2, 3, 5, 7, 9, 10}, {0, 2, 4, 5, 7, 9, 10},
	{0, 2, 3, 5, 7, 8, 11}, {0, 1, 3, 5, 7, 8, 10}, {0, 2, 4, 6, 7, 9, 11}};   /* MAJOR .. LYDIAN */
/* FREE: Plaits' eleven chords (chord_bank.cc), four notes each, in cents over the root (OCT and 5TH double a note a
 * cent apart, as Plaits' do) */
#define AC_NF 11
static const s16 free_cents[AC_NF][4] __attribute__((section(".lxr_ro"), aligned(4))) = {
	{0, 1, 1199, 1200}, {0, 700, 701, 1200}, {0, 500, 700, 1200}, {0, 300, 700, 1200}, {0, 300, 700, 1000},
	{0, 300, 1000, 1400}, {0, 300, 1000, 1700}, {0, 200, 900, 1600}, {0, 400, 1100, 1400}, {0, 400, 700, 1100},
	{0, 400, 700, 1200}};
static const char *const free_names[AC_NF] __attribute__((section(".lxr_ro"), aligned(4))) = {
	"OCT", "5TH", "SUS4", "MIN", "MIN7", "MIN9", "MIN11", "6/9", "MAJ9", "MAJ7", "MAJ"};
/* in a key: eight sizes, four notes as scale steps from the chord's degree (7: the octave), low to high */
static const s8 key_types[8][4] __attribute__((section(".lxr_ro"), aligned(4))) = {
	{0, 2, 4, 7}, {0, 2, 4, 6}, {0, 2, 6, 8}, {0, 2, 4, 8}, {0, 1, 4, 7}, {0, 3, 4, 7}, {0, 2, 4, 5}, {0, 4, 4, 7}};
static const char *const key_names[8] __attribute__((section(".lxr_ro"), aligned(4))) = {
	"TRIAD", "7TH", "9TH", "ADD9", "SUS2", "SUS4", "6TH", "POWER"};
/* the progressions: degrees (0 = I) and their mode when SCALE is FREE (0 major, 1 minor) */
static const u8 progs[16][5] __attribute__((section(".lxr_ro"), aligned(4))) = {
	{0, 4, 5, 3, 0}, {0, 5, 3, 4, 0}, {5, 3, 0, 4, 0}, {0, 3, 4, 3, 0}, {1, 4, 0, 0, 0}, {0, 5, 1, 4, 0},
	{3, 4, 2, 5, 0}, {0, 2, 3, 4, 0}, {0, 3, 5, 4, 0}, {0, 4, 3, 4, 0}, {0, 5, 2, 6, 1}, {0, 3, 4, 0, 1},
	{0, 6, 5, 6, 1}, {0, 3, 6, 2, 1}, {0, 5, 3, 4, 1}, {0, 3, 5, 4, 1}};
static const char *const prog_names[18] __attribute__((section(".lxr_ro"), aligned(4))) = {
	"OFF", "I-V-vi-IV", "I-vi-IV-V", "vi-IV-I-V", "I-IV-V-IV", "ii-V-I-I", "I-vi-ii-V", "IV-V-iii-vi",
	"I-iii-IV-V", "I-IV-vi-V", "I-V-IV-V", "i-VI-III-VII", "i-iv-v-i", "i-VII-VI-VII", "i-iv-VII-III",
	"i-VI-iv-v", "i-iv-VI-v", "USER"};
static const char *const note_names[12] __attribute__((section(".lxr_ro"), aligned(4))) = {
	"C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"};

/* Plaits' registrations (chord_engine.cc): the levels of the saw and the square at 8', 4' and 2', Q15 */
static const s16 ac_reg[8][6] __attribute__((section(".lxr_ro"), aligned(4))) = {
	{0, 32768 - 1, 0, 0, 0, 0}, {32767, 0, 0, 0, 0, 0}, {16384, 0, 16384, 0, 0, 0},
	{10813, 0, 10813, 0, 10813, 0}, {10813, 0, 0, 10813, 0, 10813}, {16384, 0, 0, 0, 0, 16384},
	{0, 16384, 0, 0, 0, 16384}, {0, 3277, 3277, 0, 6554, 19661}};
/* the morph at which each voice turns from divide-down to wavetable (fade_point), Q16 */
static const u16 ac_fade[5] __attribute__((section(".lxr_ro"), aligned(4))) = {36045, 30802, 32113, 33423, 34734};

static s32 adv_wrap(s32 p, s32 len);

/* ---- the voice ---------------------------------------------------------------------------------------------- */
#define AC_DL 512                               /* the ensemble's line: 10.7 ms, kept twice (reads never wrap) */
typedef struct {
	u32 dph[5];                             /* the divide-down oscillators: phase (2^32: 8 segments, a cycle) */
	s32 dnx[5];                             /* ...and the sample waiting (polyBLEP's next), Q27 */
	u32 wph[5];                             /* the wavetable oscillators: phase */
	s32 wx[5], wl1[5], wl2[5], wsh[5];      /* ...the last read, the differentiator's and the low-pass's states, and
						 * the scale they are kept at */
	u8 won[5];                              /* ...sounding the block before */
	s32 dtab[5][19];                        /* the divide-downs' segments: jumps D (0-7), 2^30 / inc (8), (9), ends E
						 * (10-17), the slope (18) */
	u32 dkey[5];                            /* ...what they were made for (0: nothing yet) */
	u32 hkey, hver;                         /* the registration, and a count of its changes */
	u8 nidx[5];                             /* each voice's note of the chord */
	s16 namp[5];                            /* ...its level (0.25 = 8192), Q15 */
	s8 noct[5];                             /* ...its octave over the note (-2 .. 3) */
	s32 cur[4], tgt[4], wait[4];            /* the chord's notes, cents over MIDI 0: sounding, to come, blocks until */
	s32 ccent[4];                           /* ...the pitches cinc was made for */
	u32 cinc[4];                            /* ...their increments (48 kHz) */
	s32 mlp, tlp;                           /* MORPH and TIMBRE, smoothed (Q16) */
	s32 bwave;                              /* the wave blended into bl (-1: none yet) */
	u32 sph;                                /* the sub-oscillator's phase */
	s32 gh, gn;                             /* GRIT: the sample held, samples until the next */
	s32 drift[4];                           /* each note's drift, 1/16 cent */
	u32 seed, lfo1, lfo2;                   /* the drift's noise; the ensemble's triangles */
	s32 dw;                                 /* the ensemble's write place */
	s32 dial[4];
	const u8 *set;
	s32 pos, idx;                           /* the progression's next step (a chord a trig), and the one playing */
	s32 key;                                /* what the chord was made from (-1: remake it) */
	s32 root, pcs;                          /* the chord, for its name: its root (MIDI) and pitch classes */
	s32 started;
	s32 eco;                                /* rendering at 32 kHz (the CPU guard) */
	u32 bp[129];                            /* the wavetable: two of Plaits' waves crossfaded (MORPH), each point
						 * its value << 16 and the step to the next */
	s16 dl[2 * AC_DL];
} AcV;

static AcV ac_v[6] OVL;
static u32 ac_smax OVL;                         /* the pattern's last step seen (its length - 1) */

#define AC_STEP (*(volatile u32 *)0x40a78840)   /* the sequencer's next step (0 after the last) */
#define AC_PLAY (*(volatile u32 *)0x40a7883c)   /* 1 while it plays */

static inline u32 ac_rnd(u32 *s)
{
	*s = *s * 1664525u + 1013904223u;
	return *s;
}

/* (a x b) >> 16 for a < 2^32, b < 2^17, without 64-bit arithmetic */
static inline u32 mul16(u32 a, u32 b)
{
	return (a >> 16) * b + (((a & 0xffff) * b) >> 16);
}

static u32 note_inc(s32 n)
{
	if (n < 0)
		n = 0;
	if (n > 131)
		n = 131;
	return ac_inc12[n % 12] >> (10 - n / 12);
}

/* a pitch in cents over MIDI note 0 -> its increment at 48 kHz (2^32 a cycle) */
static u32 cent_inc(s32 c)
{
	if (c < 0)
		c = 0;
	return mul16(note_inc(c / 100), ac_cent[c % 100]);
}

/* a step (Q16, 1.0 = note 60) -> the nearest note's offset k (-48..48) */
static s32 step_note(u32 step)
{
	s32 lo = 0, hi = 97;                    /* ac_semi[i]: the lower edge of k = i - 48 */
	if (step < ac_semi[0])
		return -48;
	while (hi - lo > 1) {
		s32 m = (lo + hi) >> 1;
		if (step >= ac_semi[m])
			lo = m;
		else
			hi = m;
	}
	return lo > 96 ? 48 : lo - 48;
}

static inline s32 floordiv(s32 a, s32 b)
{
	return a >= 0 ? a / b : -((-a + b - 1) / b);
}

/* a chord's four notes, from its root note and settings: their cents over the root, low to high, into iv; its root
 * into *root */
static void ac_chord(AcV *v, s32 n, s32 trig, s32 *iv, s32 *root)
{
	const u8 *set = v->set;
	s32 scale = setv(set, S_SCALE), key = setv(set, S_KEY), prog = setv(set, S_PROG);
	s32 contour = v->dial[3] >> 8, i;
	if (prog || scale) {                    /* in a key */
		const u8 *sc;
		s32 deg, oct, typ = contour * 8 / 128;
		s32 base = 60 + key - (key >= 6 ? 12 : 0);    /* the key's tonic nearest middle C */
		if (prog) {
			s32 len = 4, d0;
			const u8 *steps;
			u8 user[8];
			if (prog == 17) {               /* USER: its steps up to the first END */
				for (len = 0; len < 8; len++) {
					s32 u = setv(set, S_U0 + len);
					if (u > 6)
						break;
					user[len] = (u8)u;
				}
				if (!len) {
					user[0] = 0;
					len = 1;
				}
				steps = user;
			} else
				steps = progs[prog - 1];
			if (trig) {                     /* the step: with the pattern, or a trig at a time */
				s32 adv = setv(set, S_ADV);
				if (AC_PLAY == 1) {
					u32 s = AC_STEP, cur;
					if (s > ac_smax)
						ac_smax = s;
					cur = s ? s - 1 : ac_smax;
					if (adv)                /* 1, 2, 4 bars: 16, 32, 64 steps a chord */
						v->idx = (s32)(cur >> (3 + adv));
					else                    /* a chord a trig, from the top on the pattern's first step */
						v->idx = cur == 0 ? 0 : v->pos;
				} else
					v->idx = v->pos;        /* (stopped: a chord a trig) */
				v->idx = adv_wrap(v->idx, len);
				v->pos = adv_wrap(v->idx + 1, len);
			}
			v->idx = adv_wrap(v->idx, len);
			d0 = steps[v->idx];
			sc = scales[scale ? scale - 1 : (prog == 17 ? 0 : progs[prog - 1][4])];
			deg = d0;
			oct = 0;
			base += n - 60;                 /* the note transposes it */
		} else {
			sc = scales[scale - 1];
			if (setv(set, S_NOTES)) {       /* DEGREES: a semitone a chord */
				s32 idx = n - 60;
				deg = idx - 7 * floordiv(idx, 7);
				oct = floordiv(idx, 7);
			} else {                        /* SNAP: the note, down into the scale */
				s32 rel = n - (60 + key), pc = rel - 12 * floordiv(rel, 12);
				oct = floordiv(rel, 12);
				base = 60 + key;
				for (deg = 6; deg > 0 && sc[deg] > pc; deg--)
					;
			}
		}
		*root = base + 12 * oct + sc[deg];
		for (i = 0; i < 4; i++) {
			s32 d = deg + key_types[typ][i];
			iv[i] = 100 * (sc[d % 7] + 12 * (d / 7) - sc[deg]);
			if (i && iv[i] <= iv[i - 1])    /* (a note twice: a cent apart, as Plaits' 5TH) */
				iv[i] = iv[i - 1] + 1;
		}
	} else {                                /* FREE: the note is the root, Contour Plaits' chord */
		s32 typ = contour * AC_NF / 128;
		*root = n;
		for (i = 0; i < 4; i++)
			iv[i] = free_cents[typ][i];
	}
}

/* (a position past a progression's end, after its settings changed) */
static s32 adv_wrap(s32 p, s32 len)
{
	return len ? (p < 0 ? 0 : p % len) : 0;
}

/* ---- ac_params: the dials and the settings, every block ---------------------------------------------------- */
void ac_params(s32 track, const s16 *td, const u8 *set)
{
	AcV *v = &ac_v[track];
	s32 i;
	for (i = 0; i < 4; i++) {
		s32 x = td[11 + i];
		v->dial[i] = x < 0 ? 0 : (x > 0x7f00 ? 0x7f00 : x);
	}
	v->set = set;
}

/* ---- the sound ---------------------------------------------------------------------------------------------- */
/* the polyBLEP residual of a jump of 2 at phase 0 (full scale +-16384), for a phase within a step of it */
static inline s32 blep(u32 ph, u32 inc, u32 r)
{
	if (ph < inc) {                             /* just after it */
		s32 x = (s32)(((ph >> 8) * r) >> 16);
		return 2 * x - ((x * x) >> 14) - 16384;
	} else {                                    /* just before it */
		s32 x = (s32)((((u32)-ph >> 8) * r) >> 16);
		return ((x * x) >> 14) - 2 * x + 16384;
	}
}

/* a band-limited square, Q14: high for the first half of the cycle */
static inline s32 sqr(u32 ph, u32 inc, u32 r)
{
	s32 s = ph < 0x80000000u ? 16384 : -16384;
	if (ph + inc < inc + inc)
		s += blep(ph, inc, r);
	if (ph - 0x80000000u + inc < inc + inc)
		s -= blep(ph - 0x80000000u, inc, r);
	return s;
}

static inline s32 soft(s32 x)                   /* a soft knee, Q14: a quarter of what passes 1, flat past 2.5 */
{
	if (x > 16384)
		return x > 40960 ? 22528 : 16384 + ((x - 16384) >> 2);
	if (x < -16384)
		return x < -40960 ? -22528 : -16384 + ((x + 16384) >> 2);
	return x;
}

/* The divide-down oscillator (Plaits' StringSynthOscillator): one phase, eight segments a cycle; the saws at 8', 4',
 * 2' and 1' are its phase, twice, four and eight times as fast, and the registration's squares are differences of
 * them, folded into the saws' levels g8, g4, g2, g1. Within a segment, the sum 2 (g8 saw8 + g4 saw4 + g2 saw2 +
 * g1 saw1) is a straight line, A[s] + S u (u the place in the segment, 0..1): a multiply a sample. At each segment's
 * start the saws that jump jump together, D[s], with Plaits' polyBLEP (a sample late, as Plaits'). Too high (a
 * segment under two samples), it plays an octave down with the registration an octave up, as Plaits does.
 * acc += the voice, Q27 (1.0 = 2^27). harm: the registration, seven levels (saw, square at 8', 4', 2'; saw 1'), Q15;
 * gain Q15. */
static HOT void dd_render(s32 *acc, AcV *v, s32 k, u32 inc, s32 gain, const s32 *harm, s32 n)
{
	s32 sh = 0, *D = v->dtab[k], *E = D + 10, S14, prev, seg, rem, Ae, *end = acc + n;
	u32 ph, key;
	while (inc > (1u << 28)) {
		sh += 2;
		inc >>= 1;
	}
	if (sh >= 8)
		return;
	key = (u32)gain | (u32)sh << 14 | v->hver << 17;
	if (key != v->dkey[k]) {                /* (the same as the block before: kept) */
		s32 r[7], g8, g4, g2, g1, q8, q4, S, A[8];
		v->dkey[k] = key;
		for (g1 = 0; g1 < 7; g1++)
			r[g1] = g1 < sh ? 0 : harm[g1 - sh];
		g8 = ((r[0] + 2 * r[1]) * gain) >> 15;
		g4 = ((r[2] - r[1] + 2 * r[3]) * gain) >> 15;
		g2 = ((r[4] - r[3] + 2 * r[5]) * gain) >> 15;
		g1 = ((r[6] - r[5]) * gain) >> 15;
		q8 = g8 >> 2;
		q4 = g4 >> 1;
		S = q8 + q4 + g2 + 2 * g1;
		/* each segment's start, A[s] = A[0] + s g8 / 4 + (s & 3) g4 / 2 + (s & 1) g2 (Q15), the jump into it
		 * D[s], and where its line ends, E[s] (Q27) */
		A[0] = -g8 - g4 - g2 - g1;
		A[1] = A[0] + q8 + q4 + g2;
		A[2] = A[0] + 2 * q8 + 2 * q4;
		A[3] = A[1] + 2 * q8 + 2 * q4;
		A[4] = A[0] + 4 * q8;
		A[5] = A[1] + 4 * q8;
		A[6] = A[2] + 4 * q8;
		A[7] = A[3] + 4 * q8;
		for (seg = 0; seg < 8; seg++) {
			D[seg] = A[seg] - A[(seg - 1) & 7] - S;
			E[seg] = (A[seg] + S) << 12;
		}
		D[18] = S >> 1;
	}
	S14 = D[18];
	D[8] = (s32)((1u << 30) / ((inc >> 8) | 1));   /* 2^30 / inc: a phase -> samples, Q14 */
	ph = v->dph[k];
	prev = v->dnx[k];
	/* rem: how much of the segment is left (2^29 a segment); the line falls from its end, E, by S14 x (rem >> 16).
	 * Ten instructions a sample; at a new segment, the jump D (if any) band-limited: t, how far past it in samples
	 * (Q14), puts d t^2 / 2 on the sample before (Plaits' this_sample) and -d (1 - t)^2 / 2 on this one */
	seg = (s32)(ph >> 29) << 2;
	rem = (s32)(0x20000000u - (ph & 0x1fffffff));
	Ae = E[seg >> 2];
	if (acc < end) {
		s32 t, u;
		__asm__ volatile(
			"1:	sub.l	%[inc],%[rem]\n"
			"	jble	2f\n"
			"	add.l	%[prev],(%[acc])+\n"
			"	move.l	%[rem],%[t]\n"
			"	swap	%[t]\n"
			"	muls.w	%[S],%[t]\n"
			"	move.l	%[Ae],%[prev]\n"
			"	sub.l	%[t],%[prev]\n"
			"	cmpa.l	%[end],%[acc]\n"
			"	jbcs	1b\n"
			"	jbra	9f\n"
			"2:	addq.l	#4,%[seg]\n"           /* a new segment */
			"	moveq	#28,%[t]\n"
			"	and.l	%[t],%[seg]\n"
			"	move.l	(%[E],%[seg].l),%[Ae]\n"
			"	add.l	#0x20000000,%[rem]\n"
			"	move.l	(%[D],%[seg].l),%[u]\n"
			"	jbeq	3f\n"
			"	move.l	%[u],36(%[D])\n"        /* d */
			"	move.l	#0x20000000,%[t]\n"
			"	sub.l	%[rem],%[t]\n"
			"	lsr.l	#8,%[t]\n"
			"	mulu.l	32(%[D]),%[t]\n"
			"	clr.w	%[t]\n"
			"	swap	%[t]\n"                 /* t, Q14 */
			"	cmp.l	#16384,%[t]\n"
			"	jbls	4f\n"
			"	move.l	#16384,%[t]\n"
			"4:	move.l	%[t],%[u]\n"
			"	muls.w	%[t],%[u]\n"
			"	asr.l	#7,%[u]\n"
			"	asr.l	#7,%[u]\n"              /* t^2, Q14 */
			"	add.l	%[t],%[t]\n"
			"	neg.l	%[t]\n"
			"	add.l	%[u],%[t]\n"
			"	add.l	#16384,%[t]\n"          /* (1 - t)^2 */
			"	muls.l	36(%[D]),%[u]\n"
			"	asr.l	#3,%[u]\n"
			"	add.l	%[prev],%[u]\n"
			"	add.l	%[u],(%[acc])+\n"       /* this sample: prev + d t^2 / 2 */
			"	muls.l	36(%[D]),%[t]\n"
			"	asr.l	#3,%[t]\n"
			"	move.l	%[Ae],%[prev]\n"
			"	sub.l	%[t],%[prev]\n"
			"	move.l	%[rem],%[t]\n"
			"	swap	%[t]\n"
			"	muls.w	%[S],%[t]\n"
			"	sub.l	%[t],%[prev]\n"
			"	cmpa.l	%[end],%[acc]\n"
			"	jbcs	1b\n"
			"	jbra	9f\n"
			"3:	add.l	%[prev],(%[acc])+\n"   /* (no jump) */
			"	move.l	%[rem],%[t]\n"
			"	swap	%[t]\n"
			"	muls.w	%[S],%[t]\n"
			"	move.l	%[Ae],%[prev]\n"
			"	sub.l	%[t],%[prev]\n"
			"	cmpa.l	%[end],%[acc]\n"
			"	jbcs	1b\n"
			"9:\n"
			: [acc] "+a"(acc), [rem] "+d"(rem), [prev] "+d"(prev), [Ae] "+d"(Ae), [seg] "+d"(seg),
			  [t] "=&d"(t), [u] "=&d"(u)
			: [end] "a"(end), [inc] "d"(inc), [S] "d"(S14), [D] "a"(D), [E] "a"(E)
			: "cc", "memory");
	}
	v->dph[k] = ((u32)seg << 27) + (0x20000000u - (u32)rem);
	v->dnx[k] = prev;
}

/* the wave at a phase, Q15 (linearly between its 128 points: each held as its value << 16 and the step to the next) */
static inline s32 wt_at(const u32 *b, u32 ph)
{
	u32 p = b[ph >> 25];
	return ((s32)(p & 0xffff0000u) >> 1) + (s32)(s16)p * (s32)((ph >> 10) & 0x7fff);
}

/* The wavetable oscillator (Plaits' WavetableOscillator<128, 15>): the wave's integral read, differentiated (each
 * sample's difference: the wave averaged over the sample, so it is band-limited), then under 375 Hz (128 points a
 * cycle slower than the samples) both through Plaits' one-pole low-pass at 128 x the pitch. The differences are kept
 * at a scale that follows the pitch (sh), so a low note keeps its bits. 22 instructions a sample (34 with the
 * low-pass). acc += the voice, Q27; amp Q15. */
static HOT void wt_render(s32 *acc, AcV *v, s32 k, u32 inc, s32 amp, s32 fresh, s32 n)
{
	const u32 *b = v->bp;
	s32 sh = 0, c, xp, st[4], *end = acc + n;
	u32 ph = v->wph[k];
	if (inc > (1u << 30))
		inc = 1u << 30;                 /* (Plaits' kMaxFrequency: a quarter of the rate) */
	if (inc < (1u << 16))
		inc = 1u << 16;
	amp = (amp * (32768 - (s32)(inc >> 16))) >> 15;    /* x (1 - 2 f) */
	sh = inc >> 25 ? 9 : (inc >> 21 ? 5 : 0);
	while ((inc >> sh) >= (1u << 17))       /* (inc >> sh: under 2^17) */
		sh++;
	st[0] = (s32)(((u32)amp << 16) / (inc >> sh));     /* K: (z K) >> 4 is the sample, Q27 */
	c = (s32)(inc >> 13);                   /* the low-pass: 128 f, Q12 */
	st[2] = c;
	xp = v->wx[k];
	st[1] = v->wl1[k];
	st[3] = v->wl2[k];
	if (!v->won[k]) {                       /* starting: from where it stands, still */
		xp = wt_at(b, ph);
		st[1] = st[3] = 0;
	} else {
		if (fresh)                      /* the wave changed: its last read again, in the new wave */
			xp = wt_at(b, ph);
		if (v->wsh[k] != sh) {          /* the scale changed with the pitch */
			s32 d = v->wsh[k] - sh;
			st[1] = d > 0 ? st[1] << d : st[1] >> -d;
			st[3] = d > 0 ? st[3] << d : st[3] >> -d;
		}
	}
	if (acc < end) {
		s32 j, x, t, c23 = 23;
#define WT_READ	"1:	add.l	%[inc],%[ph]\n"                                                      \
		"	move.l	%[ph],%[j]\n"                                                           \
		"	lsr.l	%[c23],%[j]\n"                                                          \
		"	and.l	#0x1fc,%[j]\n"                                                          \
		"	move.l	(%[b],%[j].l),%[x]\n"                                                   \
		"	move.l	%[ph],%[t]\n"                                                           \
		"	lsr.l	#8,%[t]\n"                                                              \
		"	lsr.l	#2,%[t]\n"                                                              \
		"	and.l	#0x7fff,%[t]\n"                                                         \
		"	muls.w	%[x],%[t]\n"                                                            \
		"	clr.w	%[x]\n"                                                                 \
		"	asr.l	#1,%[x]\n"                                                              \
		"	add.l	%[t],%[x]\n"                   /* the integral here, Q15 */             \
		"	move.l	%[x],%[t]\n"                                                            \
		"	sub.l	%[xp],%[t]\n"                                                           \
		"	move.l	%[x],%[xp]\n"                                                           \
		"	asr.l	%[sh],%[t]\n"                  /* z: the difference, scaled */
		if (c < 4096)
			__asm__ volatile(
				WT_READ
				"	sub.l	4(%[st]),%[t]\n"       /* the low-pass, twice: l += (z - l) c */
				"	muls.l	8(%[st]),%[t]\n"
				"	asr.l	#8,%[t]\n"
				"	asr.l	#4,%[t]\n"
				"	add.l	4(%[st]),%[t]\n"
				"	move.l	%[t],4(%[st])\n"
				"	sub.l	12(%[st]),%[t]\n"
				"	muls.l	8(%[st]),%[t]\n"
				"	asr.l	#8,%[t]\n"
				"	asr.l	#4,%[t]\n"
				"	add.l	12(%[st]),%[t]\n"
				"	move.l	%[t],12(%[st])\n"
				"	muls.l	(%[st]),%[t]\n"
				"	asr.l	#4,%[t]\n"
				"	add.l	%[t],(%[acc])+\n"
				"	cmpa.l	%[end],%[acc]\n"
				"	jbcs	1b\n"
				: [acc] "+a"(acc), [ph] "+d"(ph), [xp] "+d"(xp), [j] "=&d"(j), [x] "=&d"(x), [t] "=&d"(t)
				: [end] "a"(end), [inc] "d"(inc), [c23] "d"(c23), [sh] "d"(sh), [b] "a"(b), [st] "a"(st)
				: "cc", "memory");
		else {
			__asm__ volatile(
				WT_READ
				"	muls.l	(%[st]),%[t]\n"
				"	asr.l	#4,%[t]\n"
				"	add.l	%[t],(%[acc])+\n"
				"	cmpa.l	%[end],%[acc]\n"
				"	jbcs	1b\n"
				: [acc] "+a"(acc), [ph] "+d"(ph), [xp] "+d"(xp), [j] "=&d"(j), [x] "=&d"(x), [t] "=&d"(t)
				: [end] "a"(end), [inc] "d"(inc), [c23] "d"(c23), [sh] "d"(sh), [b] "a"(b), [st] "a"(st)
				: "cc", "memory");
			st[1] = st[3] = 0;
		}
#undef WT_READ
	}
	v->wph[k] = ph;
	v->wx[k] = xp;
	v->wl1[k] = st[1];
	v->wl2[k] = st[3];
	v->wsh[k] = sh;
	v->won[k] = 1;
}

HOT void ac_fill(s32 track, u32 step, s32 machine)
{
	AcV *v = &ac_v[track];
	s32 *out = sampler_buf + 8;
	s32 i, k, n, key, eco, trig = dr_trig[track];
	u32 fine;
	(void)machine;
	if (!step)
		step = 0x10000;
	dr_trig[track] = 0;
	k = step_note(step);
	n = 60 + k;
	{                                           /* the step's cents past its note, Q16: step / 2^(k/12), both
						     * scaled up to 2^20 .. 2^21 first (|step - ratio| < 2^17) */
		u32 r = ac_ratio[k + 48], s = step;
		while (r < (1u << 20)) {
			r <<= 1;
			s <<= 1;
		}
		fine = (u32)(65536 + (((s32)(s - r) << 14) / (s32)(r >> 2)));
	}
	/* ---- the chord: on a trig, or when what it is made from changes ---- */
	key = k + 64 + ((v->dial[3] >> 8) << 7);
	if (v->set) {                               /* (the settings' bytes, a word at a time) */
		const u32 *w = (const u32 *)v->set;
		for (i = 0; i < AC_SET / 4; i++)
			key = (key << 3 | (u32)key >> 29) ^ (s32)w[i];
	}
	if (trig || key != v->key || !v->started) {
		s32 iv[4], root, strum = setv(v->set, S_STRUM) * 3;
		ac_chord(v, n, trig, iv, &root);
		v->root = root;
		v->pcs = 0;
		for (i = 0; i < 4; i++) {
			v->pcs |= 1 << (((iv[i] + 50) / 100) % 12);
			v->tgt[i] = root * 100 + iv[i];
			if (!v->started)
				v->cur[i] = v->tgt[i];
			v->wait[i] = trig ? i * strum : 0;
		}
		if (!v->started) {
			v->seed = 0x9e3779b9u * (u32)(track + 1);
			for (i = 0; i < 5; i++) {
				v->dph[i] = ac_rnd(&v->seed);
				v->wph[i] = ac_rnd(&v->seed);
			}
			v->mlp = (v->dial[2] << 8) / 127;
			v->tlp = (v->dial[1] << 8) / 127;
			v->bwave = -1;
			for (i = 0; i < 4; i++)
				v->ccent[i] = -1;
		}
		v->key = key;
		v->started = 1;
	}
	/* ---- the rate: 48 kHz, or 32 kHz when the CPU guard asks (guard.inc: gd_eco). eco_n (src/lxr/eco_rs.c, as
	 * DX's) gives the samples to render, 32 or 21-22; the end makes them the block's 32 frames (linearly at 32 kHz,
	 * a copy two samples late at 48 kHz), so a change of rate carries on from the same place in the sound. At 32 kHz
	 * the increments are x 1.5 and the ensemble's times two thirds as many samples ---- */
	eco = (gd_eco >> track) & 1;
	/* (back to 48 kHz on the next trig: an edge would show the resampling's change of spacing mid-note; down to
	 * 32 kHz is clean) */
	if (v->eco && !eco && !trig)
		eco = 1;
	v->eco = eco;
	n = eco_n(track, eco);
	{
		s32 acc[32], harm[7], wf, wi, fresh = 0, inv, I, fr, nrot, rot, mt;
		s32 drift = setv(v->set, S_DRIFT);
		/* ---- MORPH and TIMBRE, smoothed as Plaits' (0.1 a 12-sample block: a quarter a block of ours) ---- */
		v->mlp += (((v->dial[2] << 8) / 127) - v->mlp) >> 2;
		v->tlp += (((v->dial[1] << 8) / 127) - v->tlp) >> 2;
		/* the registration: 1 - 2.15 MORPH, over Plaits' eight rows */
		{
			s32 r = 65536 - ((v->mlp * 2202) >> 10), p, ri, rf;
			if (r < 0)
				r = 0;
			p = (r * 7167) >> 10;           /* x 6.999 */
			ri = p >> 16;
			rf = (p & 0xffff) >> 1;
			if (ri > 6) {
				ri = 6;
				rf = 32767;
			}
			for (i = 0; i < 6; i++) {
				s32 a = ac_reg[ri][i];
				harm[i] = a + (((ac_reg[ri + 1][i] - a) * rf) >> 15);
			}
			harm[6] = 0;
			if ((u32)(ri << 16 | rf) != v->hkey) {
				v->hkey = (u32)(ri << 16 | rf);
				v->hver = (v->hver + 1) & 0x7fff;
			}
		}
		/* the wave: (MORPH - 0.535) x 2.15 over Plaits' fifteen */
		mt = ((v->mlp - 35062) * 2202) >> 10;
		mt = mt < 0 ? 0 : (mt > 65535 ? 65535 : mt);
		wf = (mt * 14) >> 8;                     /* Q8 */
		wi = wf >> 8;
		wf &= 255;
		if (wi > 13) {
			wi = 13;
			wf = 255;
		}
		if ((wi << 8 | wf) != v->bwave) {        /* (the voices that play it read it again: fresh) */
			const s16 *w0 = ac_waves[wi], *w1 = ac_waves[wi + 1];
			s32 y0 = w0[0] + (((w1[0] - w0[0]) * wf) >> 8);
			for (i = 0; i < 129; i++) {
				s32 y1 = w0[i + 1] + (((w1[i + 1] - w0[i + 1]) * wf) >> 8);
				v->bp[i] = (u32)y0 << 16 | ((u32)(y1 - y0) & 0xffff);
				y0 = y1;
			}
			v->bwave = wi << 8 | wf;
			fresh = 1;
		}
		/* ---- the strum and the drift: the chord's notes, once a block ---- */
		for (i = 0; i < 4; i++) {
			if (v->wait[i] > 0)
				v->wait[i]--;
			else
				v->cur[i] = v->tgt[i];
			v->drift[i] += (s32)(ac_rnd(&v->seed) >> 28) - 8 + (v->drift[i] > 0 ? -1 : 1);
			if (v->drift[i] > drift * 24)
				v->drift[i] = drift * 24;
			if (v->drift[i] < -drift * 24)
				v->drift[i] = -drift * 24;
		}
		/* ---- the inversion (ChordBank::ComputeChordInversion): TIMBRE x 20; every four steps the lowest note
		 * moves to the top voice; the note moving fades from its place to the octave over it ---- */
		inv = v->tlp * 20;
		I = inv >> 16;
		if (I > 19) {
			I = 19;
			inv = (20 << 16) - 1;
		}
		fr = (inv & 0xffff) >> 1;
		nrot = I >> 2;
		rot = I & 3;
		for (i = 0; i < 4; i++) {
			s32 tv = (i - nrot + 5) % 5, pv = (tv + 4) % 5;
			s32 c = (3 + I - i) / 4 - 2;             /* x 0.25 x 2^((3 + I - i) / 4): octaves */
			if (i == rot) {
				v->noct[tv] = (s8)c;
				v->noct[pv] = (s8)(c + 1);
				v->namp[pv] = (s16)((8192 * fr) >> 15);
				v->namp[tv] = (s16)(8192 - v->namp[pv]);
				v->nidx[tv] = v->nidx[pv] = (u8)i;
			} else if (i < rot) {
				v->noct[pv] = (s8)c;
				v->namp[pv] = 8192;
				v->nidx[pv] = (u8)i;
			} else {
				v->noct[tv] = (s8)c;
				v->namp[tv] = 8192;
				v->nidx[tv] = (u8)i;
			}
		}
		for (i = 0; i < n; i++)
			acc[i] = 0;
		/* ---- the five voices ---- */
		{
			static const s8 spread[4] = {-3, 2, -1, 4};
			u32 lowest = 0xffffffffu, ndd[4], nwt[4];
			/* each note's increments: the divide-down's (Plaits' x 0.998) and the wavetable's (x 1.004 more),
			 * with the pitch's fine tuning and the drift (1/16 cent); a voice takes its note's, octaves up or
			 * down */
			for (i = 0; i < 4; i++) {
				s32 c16 = spread[i] * drift * 16 / 5 + v->drift[i];
				u32 base;
				if (v->cur[i] != v->ccent[i]) {
					v->cinc[i] = cent_inc(v->cur[i]);
					v->ccent[i] = v->cur[i];
				}
				base = mul16(v->cinc[i], fine);
				ndd[i] = mul16(base, (u32)(65536 + (c16 - 55) * 37 / 16));
				nwt[i] = mul16(base, (u32)(65536 + (c16 + 55) * 37 / 16));
				if (eco) {
					ndd[i] += ndd[i] >> 1;
					nwt[i] += nwt[i] >> 1;
				}
			}
			for (k = 0; k < 5; k++) {
				s32 ni = v->nidx[k], a = v->namp[k], wa, da, o = v->noct[k];
				u32 di, wi2;
				if (!a)
					continue;
				di = ndd[ni];
				wi2 = nwt[ni];
				if (o < 0) {
					di >>= -o;
					wi2 >>= -o;
				} else if (o) {
					di = di > (0xffffffffu >> o) ? 0xffffffffu : di << o;
					wi2 = wi2 > (0xffffffffu >> o) ? 0xffffffffu : wi2 << o;
				}
				if (di < lowest)
					lowest = di;
				/* the wavetable's share: 50 (MORPH - the voice's fade point), Q15 */
				wa = (v->mlp - (s32)ac_fade[k]) * 25;
				wa = wa < 0 ? 0 : (wa > 32768 ? 32768 : wa);
				/* the divide-down's: the rest, gone by 6 kHz (4 - 32 f) */
				da = 131072 - (s32)(di >> 12);
				da = da < 0 ? 0 : (da > 32768 ? 32768 : da);
				da = (((32768 - wa) * da) >> 15);
				if (wa)
					wt_render(acc, v, k, wi2, (a * wa) >> 15, fresh, n);
				else
					v->won[k] = 0;
				if (da)
					dd_render(acc, v, k, di, (a * da) >> 15, harm, n);
			}
			/* ---- the sub, DRIVE, GRIT, the ensemble, then the soft knee (it keeps the level under full scale:
			 * at most 22528 x 1.45) and the level ---- */
			{
				s32 sub = setv(v->set, S_SUB), driv = setv(v->set, S_DRIVE), grit = setv(v->set, S_GRIT);
				s32 ens = v->dial[0] >> 8, gs = sub * 820, dg = 2048 + driv * 700;
				s32 *fo = acc;
#define AC_OG 5939                              /* x 1.45, Q12: 1.0 -> 23757 */
				u32 sinc = lowest == 0xffffffffu ? 0 : lowest >> 1;
				if (gs || grit || ens) {
					u32 srinc = (1u << 30) / ((sinc >> 8) | 1), sp = v->sph;
					s32 gh = v->gh, gn = v->gn, hold = 1 + (grit >> 1), mask = ~((1 << (grit + 2)) - 1);
					for (i = 0; i < n; i++) {
						s32 x = acc[i] >> 13;      /* Q14 */
						if (gs) {
							sp += sinc;
							x += (sqr(sp, sinc, srinc) * gs) >> 14;
						}
						x = (x * dg) >> 12;
						if (grit) {
							if (--gn <= 0) {
								gh = x & mask;
								gn = hold;
							}
							x = gh;
						}
						fo[i] = ens ? x : (soft(x) * AC_OG) >> 12;
					}
					v->sph = sp;
					v->gh = gh;
					v->gn = gn;
				} else if (ens)
					for (i = 0; i < n; i++)
						fo[i] = ((acc[i] >> 13) * dg) >> 12;
				else
					for (i = 0; i < n; i++)
						fo[i] = (soft(((acc[i] >> 13) * dg) >> 12) * AC_OG) >> 12;
				/* the ensemble (Color): two taps of a line, moved by a slow and a fast triangle (0.63 and
				 * 6.1 Hz), the second the other way; deeper and wetter as Color goes up */
				if (ens) {
					s32 t1, t2, d1, d2, w = v->dw, dep = 40 + ens;
					s16 *dl = v->dl;
					v->lfo1 += 900000;
					v->lfo2 += 8730000;
					t1 = (s32)(v->lfo1 >> 16) - 32768;
					t1 = (t1 < 0 ? -t1 : t1) - 16384;
					t2 = (s32)(v->lfo2 >> 16) - 32768;
					t2 = (t2 < 0 ? -t2 : t2) - 16384;
					/* Q8 samples back: 5.3 ms, +-(0.8 .. 3.5 ms) slow, +-0.05 ms fast */
					d1 = (256 << 8) + ((t1 * dep) >> 6) + ((t2 * 10) >> 6);
					d2 = (256 << 8) - ((t1 * dep) >> 6) - ((t2 * 10) >> 6);
					if (eco) {
						d1 = d1 * 2 / 3;
						d2 = d2 * 2 / 3;
					}
					{
						s32 f1 = d1 & 255, f2 = d2 & 255, r1 = AC_DL - (d1 >> 8), r2 = AC_DL - (d2 >> 8);
						s32 dry = ((512 - ens) * AC_OG) >> 9, wg = (ens * AC_OG) >> 8;   /* Q12, x the level */
						s16 *p1 = dl + r1, *p2 = dl + r2;
						for (i = 0; i < n; i++) {
							s32 x = fo[i], a1 = p1[w], a2 = p2[w], y;
							a1 += ((p1[w - 1] - a1) * f1) >> 8;
							a2 += ((p2[w - 1] - a2) * f2) >> 8;
							dl[w] = dl[w + AC_DL] = (s16)(x >> 1);
							y = (x * dry + (a1 + a2) * wg) >> 12;
							/* the soft knee at the level's scale (1.45 x soft) */
							if (y > 23757)
								y = y > 59392 ? 32666 : 23757 + ((y - 23757) >> 2);
							else if (y < -23757)
								y = y < -59392 ? -32666 : -23757 + ((y + 23757) >> 2);
							fo[i] = y;
							w = (w + 1) & (AC_DL - 1);
						}
					}
					v->dw = w;
				}
				/* the samples -> the block's 32 frames, each twice: in one pass at either rate (eco_rs.c's
				 * resampling, its state shared with DX's, as a track plays one machine at a time); the block
				 * or two that realign at 48 kHz go through eco_out itself */
				{
					EcoRs *r = &eco_rs_[track];
					s32 *o = out;
					if (r->step == 65536 && r->t == 65536 && n == 32) {     /* 48 kHz: two late */
						s32 y = r->h[2] << 15;
						o[0] = o[1] = y;
						y = r->h[3] << 15;
						o[2] = o[3] = y;
						o += 4;
						for (i = 0; i < 30; i++) {
							y = fo[i] << 15;
							*o++ = y;
							*o++ = y;
						}
						r->h[0] = fo[28];
						r->h[1] = fo[29];
						r->h[2] = fo[30];
						r->h[3] = fo[31];
					} else if (r->step < 65536) {   /* 32 kHz: linearly between the samples */
						s32 xb[36], *x = xb + 3;
						u32 t = r->t, st = r->step;
						xb[0] = r->h[0];
						xb[1] = r->h[1];
						xb[2] = r->h[2];
						xb[3] = r->h[3];
						for (i = 0; i < n; i++)
							x[1 + i] = fo[i];
						for (i = 0; i < 32; i++, t += st) {
							const s32 *q = x - 2 + (t >> 16);
							s32 x0 = q[0], y;
							y = (x0 + (((q[1] - x0) * (s32)((t & 0xffff) >> 8)) >> 8)) << 15;
							o[2 * i] = o[2 * i + 1] = y;
						}
						r->t = t - ((u32)n << 16);
						r->h[0] = x[n - 3];
						r->h[1] = x[n - 2];
						r->h[2] = x[n - 1];
						r->h[3] = x[n];
					} else {
						eco_out(track, fo, n);
						for (i = 0; i < 32; i++) {
							s32 y = fo[i] << 15;
							o[2 * i] = o[2 * i + 1] = y;
						}
					}
				}
#undef AC_OG
			}
		}
	}
}

/* ac_eco(track) -> 1 while the track renders at 32 kHz (the tests) */
s32 ac_eco(s32 track)
{
	return ac_v[track].eco;
}

/* ac_notes(track, out) -> 4; the chord's notes (MIDI, where they are going) into out (the tests) */
s32 ac_notes(s32 track, s32 *out)
{
	const AcV *v = &ac_v[track];
	s32 i;
	for (i = 0; i < 4; i++)
		out[i] = (v->tgt[i] + 50) / 100;
	return 4;
}

/* ac_voices(track, out) -> 5; each voice's pitch (cents over MIDI 0, as it sounds) and level (Q15) into out[0..9]
 * (the tests) */
s32 ac_voices(s32 track, s32 *out)
{
	const AcV *v = &ac_v[track];
	s32 i;
	for (i = 0; i < 5; i++) {
		out[i] = v->cur[v->nidx[i]] + 1200 * v->noct[i];
		out[5 + i] = v->namp[i];
	}
	return 5;
}

/* ac_phases(track, out): the ten oscillators' phases, the divide-downs' then the wavetables' (the tests) */
void ac_phases(s32 track, u32 *out)
{
	const AcV *v = &ac_v[track];
	s32 i;
	for (i = 0; i < 5; i++) {
		out[i] = v->dph[i];
		out[5 + i] = v->wph[i];
	}
}

/* ---- names ---------------------------------------------------------------------------------------------------- */
/* Contour's value, as the page shows it: the chord type (FREE) or its size (in a key) */
const char *ac_cname(s32 contour, const u8 *set)
{
	if (contour < 0)
		contour = 0;
	contour >>= 8;
	if (setv(set, S_SCALE) || setv(set, S_PROG))
		return key_names[(contour > 127 ? 127 : contour) * 8 / 128];
	return free_names[(contour > 127 ? 127 : contour) * AC_NF / 128];
}

/* the chord a track plays, named (C, Am7, F#sus4 ...) into buf */
static void ac_name(const AcV *v, char *buf)
{
	static const struct { s16 pcs; char s[6]; } q[] = {
		{0x091, ""}, {0x089, "m"}, {0x491, "7"}, {0x891, "maj7"}, {0x489, "m7"}, {0x449, "m7b5"}, {0x049, "dim"},
		{0x249, "dim7"}, {0x111, "aug"}, {0x085, "sus2"}, {0x0a1, "sus4"}, {0x291, "6"}, {0x289, "m6"},
		{0x095, "add9"}, {0x495, "9"}, {0x48d, "m9"}, {0x081, "5"}, {0x485, "7sus2"}, {0x4a1, "7sus4"},
		{0x895, "maj9"}, {0x08d, "madd9"}, {0x0c1, "sus#4"}, {0x083, "susb2"}, {0x889, "mM7"}, {0x445, "m7b5"},
		{0x44b, "m7b9"}, {0x493, "7b9"}, {0x001, " OCT"}, {0x40d, "m9"}, {0x429, "m11"}, {0x215, "6/9"},
		{0x815, "maj9"}, {0x415, "9"}, {0x40b, "m7b9"}, {0x811, "maj7"}, {0x411, "7"}, {0x409, "m7"}};
	const char *r = note_names[((v->root % 12) + 12) % 12], *s = "?";
	s32 i;
	if (!v->started) {
		buf[0] = '-';
		buf[1] = '-';
		buf[2] = 0;
		return;
	}
	for (i = 0; i < (s32)(sizeof q / sizeof q[0]); i++)
		if (q[i].pcs == v->pcs) {
			s = q[i].s;
			break;
		}
	while (*r)
		*buf++ = *r++;
	while (*s)
		*buf++ = *s++;
	*buf = 0;
}

/* ---- the settings page (SETTINGS + PRESET: mm_open's kind MM_ACH, lxr_glue.inc) ----------------------------- */
typedef struct {
	u8 s, max;
	const char *name;
	const char *const *vals;                /* the values' names, or 0: a number */
} AcRow;
static const char *const n_scale[8] __attribute__((section(".lxr_ro"), aligned(4))) = {
	"FREE", "MAJOR", "MINOR", "DORIAN", "MIXOLYD", "HARM MIN", "PHRYGIAN", "LYDIAN"};
static const char *const n_notes[2] __attribute__((section(".lxr_ro"), aligned(4))) = {"SNAP", "DEGREES"};
static const char *const n_adv[4] __attribute__((section(".lxr_ro"), aligned(4))) = {"TRIG", "1 BAR", "2 BARS", "4 BARS"};
static const char *const n_deg[8] __attribute__((section(".lxr_ro"), aligned(4))) = {"I", "II", "III", "IV", "V", "VI", "VII", "END"};
static const AcRow ac_rows[] __attribute__((section(".lxr_ro"), aligned(4))) = {
	{S_KEY, 11, "KEY", note_names}, {S_SCALE, 7, "SCALE", n_scale}, {S_NOTES, 1, "NOTES", n_notes},
	{S_PROG, 17, "PROG", prog_names}, {S_ADV, 3, "ADVANCE", n_adv},
	{S_U0, 7, "USER 1", n_deg}, {S_U0 + 1, 7, "USER 2", n_deg}, {S_U0 + 2, 7, "USER 3", n_deg},
	{S_U0 + 3, 7, "USER 4", n_deg}, {S_U0 + 4, 7, "USER 5", n_deg}, {S_U0 + 5, 7, "USER 6", n_deg},
	{S_U0 + 6, 7, "USER 7", n_deg}, {S_U0 + 7, 7, "USER 8", n_deg},
	{S_STRUM, 10, "STRUM", 0}, {S_SUB, 10, "SUB", 0}, {S_DRIFT, 10, "DRIFT", 0}, {S_DRIVE, 10, "DRIVE", 0},
	{S_GRIT, 10, "GRIT", 0}};
#define AC_ROWS ((s32)(sizeof ac_rows / sizeof ac_rows[0]))

static s32 am_row OVL, am_top OVL, am_edit OVL;

void ac_menu_open(void)
{
	am_row = am_top = am_edit = 0;
}

s32 ac_menu_accel(s32 knob)
{
	return knob == 1 && !am_edit ? 1 : 2;
}

/* ac_menu_turn(set, knob, clicks) -> 1: redraw. DATA moves through the rows (or, pressed, changes the value);
 * any other knob changes the selected row's value */
s32 ac_menu_turn(u8 *set, s32 knob, s32 clicks)
{
	s32 r, v;
	if (!set || !clicks)
		return 0;
	if (knob == 1 && !am_edit) {
		r = am_row + clicks;
		r = r < 0 ? 0 : (r > AC_ROWS ? AC_ROWS : r);
		if (r == am_row)
			return 0;
		am_row = r;
		if (am_row < am_top)
			am_top = am_row;
		if (am_row >= am_top + 5)
			am_top = am_row - 4;
		return 1;
	}
	if (am_row >= AC_ROWS)
		return 0;
	{
		const AcRow *w = &ac_rows[am_row];
		v = setv(set, w->s) + clicks;
		v = v < 0 ? 0 : (v > w->max ? w->max : v);
		if (v == setv(set, w->s))
			return 0;
		set[w->s] = (u8)(v + 1);
		return 1;
	}
}

/* ac_menu_press(set) -> 1: redraw. On the last row every setting back to its default; else DATA changes the value */
s32 ac_menu_press(u8 *set)
{
	s32 i;
	if (!set)
		return 0;
	if (am_row >= AC_ROWS) {
		for (i = 0; i < AC_SET; i++)
			set[i] = 0;
		am_edit = 0;
		return 1;
	}
	am_edit = !am_edit;
	return 1;
}

typedef void (*ac_rect_fn)(void *ctx, s32 x0, s32 y0, s32 x1, s32 y1, s32 colour);
typedef void (*ac_text_fn)(void *ctx, u32 font, s32 x, s32 y, s32 flags, const char *fmt, const char *s);
#define AC_RECT ((ac_rect_fn)0x40070dea)
#define AC_TEXT ((ac_text_fn)0x40071a04)

static void am_text(void *ctx, s32 x, s32 top, s32 flags, const char *s)
{
	AC_TEXT(ctx, 0x40ea14cc, x, 55 - top, flags, (const char *)0x40124b58, s);
}

static void am_box(void *ctx, s32 x0, s32 top, s32 x1, s32 bot, s32 colour)
{
	AC_RECT(ctx, x0, 63 - bot, x1, 63 - top, colour);
}

/* ac_menu_draw(ctx, set, track): the whole screen - ACHORD and the chord playing, then five rows */
void ac_menu_draw(void *ctx, const u8 *set, s32 track)
{
	char name[12], num[4];
	s32 i;
	AC_RECT(ctx, 0, 0, 127, 63, 0);
	am_text(ctx, 2, 0, 0x10, "ACHORD");
	ac_name(&ac_v[track < 0 || track > 5 ? 0 : track], name);
	am_text(ctx, 125, 0, 0x14, name);
	am_box(ctx, 0, 10, 127, 10, 1);
	if (am_top > am_row)
		am_top = am_row;
	if (am_row >= am_top + 5)
		am_top = am_row - 4;
	for (i = 0; i < 5; i++) {
		s32 r = am_top + i, top = 12 + 10 * i;
		if (r > AC_ROWS)
			break;
		if (r == AC_ROWS)
			am_text(ctx, 2, top, 0x10, "PUT BACK DEFAULTS");
		else {
			const AcRow *w = &ac_rows[r];
			s32 val = setv(set, w->s);
			const char *vs;
			if (w->vals)
				vs = w->vals[val];
			else {
				num[0] = (char)(val >= 10 ? '1' : '0' + val);
				num[1] = val >= 10 ? '0' : 0;
				num[2] = 0;
				vs = num;
			}
			am_text(ctx, 2, top, 0x10, w->name);
			am_text(ctx, 122, top, 0x14, vs);
		}
		if (r == am_row)
			am_box(ctx, am_edit ? 56 : 0, top - 1, 123, top + 8, -1);
	}
	{
		s32 all = AC_ROWS + 1, y0 = 12 + 50 * am_top / all;
		s32 y1 = 12 + 50 * (am_top + 5 < all ? am_top + 5 : all) / all - 1;
		am_box(ctx, 126, y0, 127, y1, 1);
	}
}
