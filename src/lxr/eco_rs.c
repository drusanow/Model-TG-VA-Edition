/*
 * The CPU guard's 32 kHz for DX (src/dx.inc, src/guard.inc): DX renders a block of its samples - 32 at 48 kHz, 21 or 22
 * at 32 kHz - and this makes them into the block's 32 frames at 48 kHz: linearly between them (the cheapest: DX's work
 * is mostly per operator and block, so the interpolation is much of what 32 kHz saves), two samples late, as LXR's
 * resampling. (The 4-point Hermite below serves the block or two that realign at 48 kHz.) At 48 kHz the frames are the samples, two late (a copy), so a change of rate carries on
 * from the same place in the sound; back at 48 kHz the frames run a hair faster (at most 1.6%) for a block or two,
 * until they fall on the samples again.
 *
 * Copyright (C) 2026 the Model-TG Plaits Edition contributors
 * SPDX-License-Identifier: MIT (built into src/lxr/lxr_gen.s with lxr.c, which includes it)
 */
typedef struct {
	u32 t, step;                            /* the next frame's place after h[3], Q16; samples a frame */
	s32 h[4];                               /* the block before's last four samples */
} EcoRs;

static EcoRs eco_rs_[6] OVL;

#define ECO_STEP32 ((u32)(65536.0 * 32000 / 48000 + 0.5))

/* eco_n(track, eco) -> the samples DX renders this block (at most 32) */
s32 eco_n(s32 track, s32 eco)
{
	EcoRs *r = &eco_rs_[track];
	if (!r->t)
		r->t = 65536;
	if (eco)
		r->step = ECO_STEP32;
	else {
		u32 d = (65536 - r->t) >> 5;
		r->step = 65536 + d;
		if (!d)
			r->t = 65536;
	}
	return (s32)((r->t + 32 * r->step - 1) >> 16);
}

/* eco_out(track, buf, n): buf's n samples -> its 32 frames */
void eco_out(s32 track, s32 *buf, s32 n)
{
	EcoRs *r = &eco_rs_[track];
	s32 xb[32 + 4], *x = xb + 3, i;
	if (r->step == 65536 && r->t == 65536 && n == 32) {     /* 48 kHz: the frames are the samples, two late - in place */
		s32 h2 = r->h[2], h3 = r->h[3];
		r->h[0] = buf[28];
		r->h[1] = buf[29];
		r->h[2] = buf[30];
		r->h[3] = buf[31];
		for (i = 31; i >= 2; i--)
			buf[i] = buf[i - 2];
		buf[1] = h3;
		buf[0] = h2;
		return;
	}
	xb[0] = r->h[0];
	xb[1] = r->h[1];
	xb[2] = r->h[2];
	xb[3] = r->h[3];
	for (i = 0; i < n; i++)
		x[1 + i] = buf[i];
	if (r->step == 65536 && r->t == 65536) {
		for (i = 0; i < 32; i++)
			buf[i] = x[i - 1];
	} else if (r->step < 65536) {           /* 32 kHz: linear (the guard's lower rate: cheaper than the 4 points;
		                                     * the last frame's place is under n - 2 samples on: no clamp) */
		u32 t = r->t, st = r->step;
		const s32 *xm = x - 2;
		s32 *o = buf, *e = buf + 32;
		do {
			const s32 *q = xm + (t >> 16);
			s32 x0 = q[0];
			*o++ = x0 + (((q[1] - x0) * (s32)((t & 0xffff) >> 8)) >> 8);
			t += st;
		} while (o < e);
		r->t = t - ((u32)n << 16);
	} else {
		u32 t = r->t;
		for (i = 0; i < 32; i++, t += r->step) {
			s32 k = (s32)(t >> 16) - 2, fr = (s32)(t & 0xffff) >> 8;   /* the place, Q8 (the sums are 18-bit) */
			s32 xm1, x0, x1, x2, c1, c2, c3;
			if (k > n - 2) {
				k = n - 2;
				fr = 255;
			}
			xm1 = x[k - 1];
			x0 = x[k];
			x1 = x[k + 1];
			x2 = x[k + 2];
			c1 = (x1 - xm1) >> 1;
			c2 = xm1 - ((5 * x0) >> 1) + 2 * x1 - (x2 >> 1);
			c3 = ((x2 - xm1) >> 1) + ((3 * (x0 - x1)) >> 1);
			buf[i] = x0 + ((((((((c3 * fr) >> 8) + c2) * fr) >> 8) + c1) * fr) >> 8);
		}
		r->t = t - ((u32)n << 16);
	}
	r->h[0] = x[n - 3];
	r->h[1] = x[n - 2];
	r->h[2] = x[n - 1];
	r->h[3] = x[n];
}

/*
 * The CPU guard's lower rate for the 96 kHz renders (VA, src/va_synth.inc; PLAITS' 96 kHz engines, src/plaits.inc).
 * They fill the Sampler's 64-sample window at 96 kHz, which the stock decimator brings to 48.
 *
 * VA at 32 kHz: va_eco_n gives the samples to render (21 or 22), va_eco_out makes them the 64 at 96 kHz by linear
 * interpolation. Exact in thirds: output j is at T + j thirds of an input sample, counted from a[0], the block before's
 * second-last sample (a[1] its last, a[2..n+1] this block's); T cycles 2, 3, 4, so the voice runs one 32 kHz sample
 * late. va_eco_keep, at 96 kHz, keeps the last two samples a 32 kHz block would start from, so a change of rate
 * carries on from the same place.
 *
 * PLAITS at 48 kHz: the engine writes 32 samples into the window's first half; mi_half_out spreads them to 64 from the
 * end, each output pair the midpoint with the sample before and the sample (as MODL's own spread does); mi_half_keep
 * keeps the last sample at 96 kHz.
 */
typedef struct {
	s32 h0, h1, t;                          /* the last two samples; the next output's place, thirds */
} VaEco;
static VaEco va_eco_[6] OVL;
static s32 mi_half_h_[6] OVL;

s32 va_eco_n(s32 track)
{
	VaEco *r = &va_eco_[track];
	if (r->t < 2 || r->t > 4)
		r->t = 3;
	return (r->t + 63 + 2) / 3 - 1;
}

/* acc: n sums (Q8 x the 15-bit wave, as va_fill's) -> dst: 64 samples, held and << 15 as va_fill writes them. Each
 * input interval a[k]..a[k+1] gives its outputs at 0, 1/3 and 2/3 of the way: no division a sample. */
void va_eco_out(s32 track, const s32 *acc, s32 n, s32 *dst)
{
	VaEco *r = &va_eco_[track];
	s32 a[34], i, k, f, *o = dst, *e = dst + 64;
	a[0] = r->h0 << 15;
	a[1] = r->h1 << 15;
	for (i = 0; i < n; i++) {
		s32 v = acc[i] >> 8;
		if (v > 32767)
			v = 32767;
		if (v < -32767)
			v = -32767;
		a[2 + i] = v << 15;
	}
	k = r->t / 3;                                   /* t is 2, 3 or 4: k 0 or 1, once a block */
	f = r->t - 3 * k;
	{
		s32 x = a[k], d3 = ((a[k + 1] >> 15) - (x >> 15)) * 10923;   /* a third of the step, << 15 */
		if (f == 1)
			*o++ = x + d3;
		if (f)
			*o++ = x + 2 * d3, k++;
	}
	while (e - o >= 3) {                            /* whole steps: three outputs each */
		s32 x = a[k], d3 = ((a[k + 1] >> 15) - (x >> 15)) * 10923;
		o[0] = x;
		o[1] = x + d3;
		o[2] = x + d3 + d3;
		o += 3;
		k++;
	}
	f = e - o;                                      /* 0, 1 or 2 left */
	if (f) {
		s32 x = a[k], d3 = ((a[k + 1] >> 15) - (x >> 15)) * 10923;
		o[0] = x;
		if (f == 2)
			o[1] = x + d3;
	}
	r->t = 3 * k + f - 3 * n;                       /* the next output's place, from the new a[0] */
	r->h0 = a[n] >> 15;
	r->h1 = a[n + 1] >> 15;
}

void va_eco_keep(s32 track, const s32 *dst)
{
	VaEco *r = &va_eco_[track];
	r->h0 = dst[60] >> 15;
	r->h1 = dst[63] >> 15;
	r->t = 3;
}

void mi_half_out(s32 track, s32 *w)
{
	s32 i, prev = mi_half_h_[track];
	s32 last = w[31];
	for (i = 31; i >= 0; i--) {
		s32 s = w[i], b = i ? w[i - 1] : prev;
		w[2 * i + 1] = s;
		w[2 * i] = (s >> 1) + (b >> 1);
	}
	mi_half_h_[track] = last;
}

void mi_half_keep(s32 track, const s32 *w)
{
	mi_half_h_[track] = w[63];
}
