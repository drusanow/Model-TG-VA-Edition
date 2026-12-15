#!/usr/bin/env python3
"""Host tests for the CPU guard (src/guard.inc) and the LXR Rate option.

The guard: over GD_HI percent for GD_HOT blocks in a row, first a DX or LXR track goes to 32 kHz (the costliest),
then, with none left to slow, the new machines' oldest sounding note (at least GD_AGE blocks old) fades out over
10.7 ms (gv_gain, amp_hook) and goes idle (voice_quiet) until its next trig; one step at most every GD_COOL blocks;
back to 48 kHz when silent or after a calm second; never a stock machine or the Sampler; OFF does nothing. Device Config's two rows turn it and LXR Rate. LXR at 48 kHz: the
same pitches and lengths, cheaper.

    python3 -m unittest tests.test_guard -v
"""
import os, sys, struct, unittest

import numpy as np

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from va_emu import *  # noqa
from test_lfocc import Stubs
import test_lxr as L
import test_dx as X

GD_HI, GD_HOT, GD_AGE, GD_COOL, GD_CALM = 90, 4, 24, 12, 1500
GD_FADE_BLOCKS = 16                               # 512 samples
VA, DRUM, PLAITS, DX, LXR = 7, 8, 11, 12, 13
VOICE = SCRATCH + 0x30000                         # six stand-in voices, 0x400 apart
OUT = SCRATCH + 0x38000


class Base(unittest.TestCase):
    def setUp(self):
        self.e = e = L.emu()
        self.s = e.sym
        e.w32(self.s['gd_on'], 1)
        e.w32(self.s['gd_mask'], 0)
        e.w32(self.s['gd_cool'], 0)
        e.w32(self.s['gd_count'], 0)
        for t in range(6):
            e.w32(e.arr('trk_mach', t), 0)
            e.w8(self.s['sv_idle'] + t, 1)
            e.w32(e.arr('gv_gain', t), 32768)
            e.w32(e.arr('gd_age', t), 0)

    def sounding(self, t, mach, age):
        e = self.e
        e.w32(e.arr('trk_mach', t), mach)
        e.w8(self.s['sv_idle'] + t, 0)
        e.w32(e.arr('gd_age', t), age)

    def block(self, load):
        self.e.run('gd_block', regs={D[0]: load})
        self.assertEqual(self.e.d(0), load)           # kept for prof_end

    def mask(self):
        return self.e.r32(self.s['gd_mask'])


class TChoose(Base):
    """Over GD_HI for GD_HOT blocks in a row: first a DX or LXR track to 32 kHz (the costliest), then, with none left
    to slow, the oldest new-machine note ends; one step every GD_COOL blocks; back to 48 kHz when silent or calm."""
    def hot(self, n=GD_HOT, load=99):
        for _ in range(n):
            self.block(load)

    def eco(self):
        return self.e.r32(self.s['gd_eco'])

    def cost(self, t, c):
        self.e.w32(self.e.arr('prof_trk', t), c)

    def test_under_the_line_nothing(self):
        self.sounding(2, LXR, 500)
        for load in (0, 50, GD_HI) * 4:
            self.block(load)
        self.assertEqual((self.mask(), self.eco()), (0, 0))
        self.assertEqual(self.e.r32(self.e.arr('gd_age', 2)), 512)   # every track a block older

    def test_one_block_alone_is_not_an_overload(self):
        self.sounding(2, LXR, 500)
        for _ in range(5):
            self.hot(GD_HOT - 1)
            self.block(50)                            # the streak broken
        self.assertEqual((self.mask(), self.eco()), (0, 0))
        self.hot()
        self.assertEqual(self.eco(), 1 << 2)

    def test_the_costliest_slows_first(self):
        self.sounding(0, 3, 900)                      # a stock machine: never
        self.sounding(1, PLAITS, 800)                 # PLAITS: not slowed (it would end)
        self.sounding(2, LXR, 300)
        self.sounding(3, DX, 400)
        self.sounding(4, LXR, 100)
        for t, c in ((1, 9000), (2, 500), (3, 700), (4, 600)):
            self.cost(t, c)
        self.hot()
        self.assertEqual((self.eco(), self.mask()), (1 << 3, 0))
        self.hot(GD_COOL)                             # measured again first
        self.assertEqual(self.eco(), 1 << 3)
        self.block(99)
        self.assertEqual(self.eco(), (1 << 3) | (1 << 4))
        self.hot(GD_COOL + 1)
        self.assertEqual(self.eco(), (1 << 2) | (1 << 3) | (1 << 4))
        self.assertEqual(self.mask(), 0)
        self.hot(GD_COOL + 1)                         # none left to slow: the oldest note ends
        self.assertEqual(self.mask(), 1 << 1)
        self.assertEqual(self.e.r32(self.s['gd_count']), 1)

    def test_achord_slows_too(self):
        self.sounding(2, 14, 300)                     # ACHORD
        self.sounding(3, PLAITS, 900)
        self.hot()
        self.assertEqual((self.eco(), self.mask()), (1 << 2, 0))

    def test_va_slows_before_a_note_ends(self):
        self.sounding(2, VA, 300)
        self.sounding(3, DRUM, 900)
        self.hot()
        self.assertEqual((self.eco(), self.mask()), (1 << 2, 0))

    def test_the_oldest_new_note_ends(self):
        self.sounding(0, 3, 900)                      # a stock machine: never
        self.sounding(1, 6, 800)                      # the Sampler: never
        self.sounding(2, DRUM, 300)                   # (VA and PLAITS' 96 kHz engines slow first:
        self.sounding(3, PLAITS, 400)                 #  this PLAITS has no engine yet)
        self.sounding(4, DRUM, 100)
        self.e.w32(self.e.arr('trk_mach', 5), VA)     # silent: never
        self.e.w32(self.e.arr('gd_age', 5), 5000)
        self.hot()
        self.assertEqual(self.mask(), 1 << 3)
        self.assertEqual(self.e.r32(self.s['gd_cool']), GD_COOL)

    def test_fresh_notes_stay(self):
        self.sounding(2, DRUM, GD_AGE - GD_HOT - 1)   # GD_AGE - 1 after the streak
        self.hot()
        self.assertEqual(self.mask(), 0)
        self.block(99)                                # now GD_AGE
        self.assertEqual(self.mask(), 1 << 2)

    def test_muted_tracks_not_ended(self):
        self.sounding(2, VA, 500)
        self.e.w32(self.e.arr('gv_gain', 2), 0)
        self.hot(3 * GD_HOT)
        self.assertEqual(self.mask(), 0)

    def test_back_to_48k_when_silent_or_calm(self):
        for t in (1, 2, 4):
            self.sounding(t, DX if t == 1 else LXR, 500)
        self.e.w32(self.s['gd_eco'], (1 << 1) | (1 << 2) | (1 << 4))
        self.e.w8(self.s['sv_idle'] + 2, 1)           # track 3 has gone silent
        self.block(80)
        self.assertEqual(self.eco(), (1 << 1) | (1 << 4))
        for _ in range(GD_CALM - 1):
            self.block(60)
        self.assertEqual(self.eco(), (1 << 1) | (1 << 4))
        self.block(60)                                # a calm second: one back
        self.assertEqual(self.eco(), 1 << 4)
        for _ in range(GD_CALM - 10):
            self.block(60)
        self.block(75)                                # (not calm: the count starts again)
        for _ in range(20):
            self.block(60)
        self.assertEqual(self.eco(), 1 << 4)
        self.e.w32(self.e.arr('trk_mach', 4), DRUM)   # no longer one it can slow: back
        self.block(60)
        self.assertEqual(self.eco(), 0)

    def test_off_does_nothing_and_restores(self):
        self.sounding(2, LXR, 500)
        self.e.w32(self.s['gd_eco'], 1 << 2)
        self.e.w32(self.s['gd_on'], 0)
        self.hot(3 * GD_HOT)
        self.assertEqual((self.mask(), self.eco()), (0, 0))

    def test_every_new_machine_can_end(self):
        for m in range(VA, LXR + 1):
            self.setUp()
            self.sounding(0, m, 100)
            self.hot(GD_HOT + 2 * (GD_COOL + 1))      # DX, LXR: slowed first, then ended
            self.assertEqual(self.mask(), 1, m)


class TNote(Base):
    """An ended note: faded by amp_hook over 512 samples, idle by voice_quiet, back on its next trig."""
    def voice(self, t):
        v = VOICE + 0x400 * t
        self.e.uc.mem_write(v, bytes(0x400))
        self.e.w32(self.e.arr('voice_ptr', t), v)
        return v

    def quiet(self, t):
        self.e.run('voice_quiet', regs={A[0]: VOICE + 0x400 * t, D[1]: t})
        return self.e.d(0)

    def amp(self, t, x=0x40000000):
        e = self.e
        e.uc.mem_write(OUT, struct.pack('>32i', *[x] * 32))
        e.run('amp_hook', stack=[OUT, VOICE + 0x400 * t])
        return struct.unpack('>32i', e.uc.mem_read(OUT, 128))

    def test_fades_slowly_then_idles_then_comes_back(self):
        e = self.e
        T = 2
        v = self.voice(T)
        self.sounding(T, LXR, 500)
        e.w8(self.s['trig_seen'] + T, 1)
        e.w32(self.s['gd_mask'], 1 << T)
        ys = []
        for _ in range(GD_FADE_BLOCKS):
            ys += self.amp(T)
        self.assertTrue(all(a >= b for a, b in zip(ys, ys[1:])))        # down, steadily...
        self.assertGreater(ys[GD_FADE_BLOCKS * 32 // 2], ys[0] // 3)    # ...over the whole 10.7 ms
        self.assertEqual(ys[-1], 0)
        steps = [a - b for a, b in zip(ys, ys[1:])]
        self.assertLess(max(steps), ys[0] // 400)                       # no jump: under 1/400 a sample
        self.assertEqual(e.r32(e.arr('gv_gain', T)), 0)
        self.assertEqual(self.quiet(T), 1)            # idle: nothing renders
        e.w32(v + 0x34, 1)                            # its next trig
        self.assertEqual(self.quiet(T), 0)
        self.assertEqual(self.mask(), 0)
        self.assertEqual(e.r32(e.arr('gv_gain', T)), 32768)   # full level at once
        self.assertEqual(e.r32(e.arr('gd_age', T)), 0)
        self.assertEqual(self.amp(T)[0], self.amp(T)[31])

    def test_a_mute_keeps_its_own_speed(self):
        e = self.e
        T = 3
        self.voice(T)
        self.sounding(T, LXR, 500)
        e.w32(self.s['mute_sil'], 1 << T)             # muted by hand: MUT's 64 samples
        y = self.amp(T)
        self.amp(T)
        self.assertEqual(e.r32(e.arr('gv_gain', T)), 0)
        e.w32(self.s['mute_sil'], 0)
        e.w32(e.arr('gv_gain', T), 32768 - 100)       # a step not dividing: no overshoot
        e.w32(self.s['gd_mask'], 1 << T)
        for _ in range(GD_FADE_BLOCKS + 1):
            self.amp(T)
        self.assertEqual(e.r32(e.arr('gv_gain', T)), 0)

    def test_a_trig_keeps_a_hand_mute(self):
        e = self.e
        T = 4
        v = self.voice(T)
        e.w32(self.s['gd_mask'], 1 << T)
        e.w32(self.s['mute_sil'], 1 << T)
        e.w32(e.arr('gv_gain', T), 0)
        e.w32(v + 0x34, 1)
        self.quiet(T)
        self.assertEqual(self.mask(), 0)
        self.assertEqual(e.r32(e.arr('gv_gain', T)), 0)
        e.w32(self.s['mute_sil'], 0)


class TRows(Base):
    """Device Config: CPU Guard (OFF / ON) and LXR Rate (44.1K / 48K)."""
    def turn(self, fn, delta):
        e = self.e
        clo = SCRATCH + 0x3f000                       # closure -> data -> 0 (no menu to redraw)
        e.w32(clo, clo + 8)
        e.w32(clo + 8, 0)
        e.run(fn, stack=[clo, 0, delta & M32])

    def test_turns(self):
        e = self.e
        for fn, var in (('gd_rot', 'gd_on'), ('lr_rot', 'lx_r48')):
            self.turn(fn, -1)
            self.assertEqual(e.r32(self.s[var]), 0, fn)
            self.turn(fn, 3)
            self.assertEqual(e.r32(self.s[var]), 1, fn)
            self.turn(fn, 0)
            self.assertEqual(e.r32(self.s[var]), 1, fn)
            self.turn(fn, -2)
            self.assertEqual(e.r32(self.s[var]), 0, fn)

    def test_defaults(self):
        e = L.emu()
        self.assertEqual((e.r32(e.sym['gd_on']), e.r32(e.sym['lx_r48'])), (1, 0))   # every boot: ON, the LXR's rate

    def test_added_to_device_config(self):
        e = self.e
        rows = []
        st = Stubs(e)
        st.set(e.sym['lm_add_row'], lambda a: rows.append(a[1]))
        e.uc.mem_write(0x40032af4, bytes.fromhex('4e75'))
        e.run_to_any('cfg_hook', (0x40032af4,))
        s = self.s
        self.assertEqual(rows, [s['id_row'], s['sys_row'], s['qm_row'], s['gd_row'], s['lr_row']])

    def test_system_page_shows_it(self):
        e = self.e
        texts = []
        st = Stubs(e)
        st.set(0x40071a04, lambda a: texts.append((a[2], bytes(e.uc.mem_read(a[6], 16)).split(b'\0')[0].decode())))
        st.set(0x40070dea, lambda a: 0)
        e.w32(self.s['sys_pg'], 0)
        for n in (0, 7, 10, 305, 99999, 123456):
            texts.clear()
            e.w32(self.s['gd_count'], n)
            e.run('sys_render', regs={D[2]: 0x5555})
            self.assertIn((36, 'GUARD %d' % min(n, 99999)), texts)
        texts.clear()
        e.w32(self.s['gd_on'], 0)
        e.run('sys_render', regs={D[2]: 0x5555})
        self.assertIn((36, 'GUARD OFF'), texts)


class TRate(unittest.TestCase):
    """LXR at 48 kHz: the same pitches and lengths, no resampling, cheaper."""
    def play(self, eng, r48, n=600):
        e = L.emu()
        e.w32(e.sym['lx_r48'], r48)
        return L.play(e, n, eng=eng)

    def test_same_pitch_and_length(self):
        for eng in (L.KICK, L.TOM, L.SNARE, L.CLAP, L.CYMB):
            a, b = self.play(eng, 0), self.play(eng, 1)
            fa, fb = L.peak_hz(a[:4800], 30, 2000), L.peak_hz(b[:4800], 30, 2000)
            self.assertLess(abs(fb / fa - 1), 0.015, L.NAMES[eng])
            ea = np.array([L.rms(a[i:i + 480]) for i in range(0, len(a) - 480, 480)])
            eb = np.array([L.rms(b[i:i + 480]) for i in range(0, len(b) - 480, 480)])
            m = (ea > ea.max() * 0.01) | (eb > eb.max() * 0.01)
            self.assertLess(np.median(np.abs(20 * np.log10((eb[m] + 1) / (ea[m] + 1)))), 0.6, L.NAMES[eng])

    def test_every_preset_sounds_bounded(self):
        for eng in range(8):
            x = self.play(eng, 1, 200)
            self.assertGreater(L.rms(x), 100, L.NAMES[eng])
            self.assertLessEqual(np.max(np.abs(x)), 32767)

    def test_switching_mid_note(self):
        e = L.emu()
        x = L.play(e, 20, eng=L.CYMB)
        e.w32(e.sym['lx_r48'], 1)
        y = L.play(e, 20, trig=False)
        e.w32(e.sym['lx_r48'], 0)
        z = L.play(e, 20, trig=False)
        self.assertGreater(L.rms(y), 100)
        self.assertGreater(L.rms(z), 100)

    def test_cheaper(self):
        for eng in range(8):
            cost = []
            for r48 in (0, 1):
                e = L.emu()
                e.w32(e.sym['lx_r48'], r48)
                L.dials(e, 0, eng, 127, 127, 127)
                e.w8(e.sym['dr_trig'], 1)
                e.count_instructions('lxr_fill', RET, stack=[0, L.STEP1, L.LX])
                cost.append(max(e.count_instructions('lxr_fill', RET, stack=[0, L.STEP1, L.LX]) for _ in range(6)))
            if os.environ.get('VA_TEST_VERBOSE'):
                print('\n  %s: %d at 44.14 kHz, %d at 48 kHz' % (L.NAMES[eng], *cost))
            self.assertLess(cost[1], 0.88 * cost[0], L.NAMES[eng])


class TRate32(unittest.TestCase):
    """The guard's 32 kHz: LXR and DX keep their pitch, length and level, a change of rate does not click, and it
    costs less."""
    @staticmethod
    def jump(x, at):
        """the largest step between two samples around `at`, against the largest in the second before and after"""
        near = np.max(np.abs(np.diff(x[at - 64:at + 64])))
        ref = max(np.max(np.abs(np.diff(x[at - 4800:at - 64]))), np.max(np.abs(np.diff(x[at + 64:at + 4800]))))
        return near / ref

    def lxr(self, eng, eco, n=600, switch=None):
        e = L.emu()
        e.w32(e.sym['gd_eco'], 1 if eco else 0)
        if switch is None:
            return L.play(e, n, eng=eng)
        a = L.play(e, switch, eng=eng)
        e.w32(e.sym['gd_eco'], 0 if eco else 1)
        return np.concatenate([a, L.play(e, n - switch, trig=False)])

    def test_lxr_same_pitch_and_length(self):
        for eng in range(8):
            a, b = self.lxr(eng, 0), self.lxr(eng, 1)
            if eng in (L.KICK, L.TOM, L.SNARE):
                fa, fb = L.peak_hz(a[:4800], 30, 2000), L.peak_hz(b[:4800], 30, 2000)
                self.assertLess(abs(fb / fa - 1), 0.015, L.NAMES[eng])
            ea = np.array([L.rms(a[i:i + 480]) for i in range(0, len(a) - 480, 480)])
            eb = np.array([L.rms(b[i:i + 480]) for i in range(0, len(b) - 480, 480)])
            m = (ea > ea.max() * 0.01) | (eb > eb.max() * 0.01)
            tol = 3.0 if eng in (L.CHAT, L.OHAT, L.CYMB) else 1.5   # (the metals lose their top above 14 kHz)
            self.assertLess(np.median(np.abs(20 * np.log10((eb[m] + 1) / (ea[m] + 1)))), tol, L.NAMES[eng])

    def test_lxr_no_click_either_way(self):
        for eng in (L.KICK, L.TOM, L.CYMB, L.OHAT):
            for eco in (0, 1):
                x = self.lxr(eng, eco, n=400, switch=150)
                self.assertLess(self.jump(x, 150 * 32), 1.5, (L.NAMES[eng], eco))

    def test_lxr_cheaper(self):
        for eng in range(8):
            cost = []
            for eco in (0, 1):
                e = L.emu()
                e.w32(e.sym['gd_eco'], eco)
                L.dials(e, 0, eng, 127, 127, 127)
                e.w8(e.sym['dr_trig'], 1)
                e.count_instructions('lxr_fill', RET, stack=[0, L.STEP1, L.LX])
                cost.append(max(e.count_instructions('lxr_fill', RET, stack=[0, L.STEP1, L.LX]) for _ in range(6)))
            if os.environ.get('VA_TEST_VERBOSE'):
                print('\n  LXR %s: %d at its rate, %d at 32 kHz' % (L.NAMES[eng], *cost))
            self.assertLess(cost[1], 0.82 * cost[0], L.NAMES[eng])

    # ---- DX ----
    def dx(self, voice, eco, n=600, switch=None, step=X.STEP1):
        e = X.emu()
        X.load(e, 0, voice)
        e.w32(e.sym['gd_eco'], 1 if eco else 0)
        if switch is None:
            return X.render(e, n, step=step)
        a = X.render(e, switch, step=step)
        e.w32(e.sym['gd_eco'], 0 if eco else 1)
        return np.concatenate([a, X.render(e, n - switch, trig=False, step=step)])

    def voices(self):
        sine = X.one(op1=X.op(ol=99))
        fm = X.one(alg=1, fb=5, op1=X.op(ol=99), op2=X.op(ol=80, coarse=2), op3=X.op(ol=99),
                   op4=X.op(ol=70, coarse=3))
        fixed = X.one(op1=X.op(ol=99, mode=1, coarse=2, fine=50))
        return {'sine': sine, 'fm': fm, 'fixed': fixed}

    def test_dx_same_pitch_and_level(self):
        for name, v in self.voices().items():
            for step in (X.STEP1, X.STEP1 * 3):        # note 60, and up 19 semitones
                a, b = self.dx(v, 0, step=step), self.dx(v, 1, step=step)
                fa, fb = X.peak_hz(a[9600:], 50, 8000), X.peak_hz(b[9600:], 50, 8000)
                self.assertLess(abs(X.cents(fb, fa)), 3, (name, step))
                self.assertLess(abs(20 * np.log10(X.rms(b[9600:]) / X.rms(a[9600:]))), 0.5, (name, step))

    def test_dx_no_click_either_way(self):
        for name, v in self.voices().items():
            for eco in (0, 1):
                x = self.dx(v, eco, n=400, switch=150)
                self.assertLess(self.jump(x, 150 * 64), 1.5, (name, eco))

    def test_dx_cheaper(self):
        v = X.G.voice('CPU', [X.op(ol=99, ams=3)] * 6, alg=1, fb=7, lfo=(60, 0, 50, 50, 1, 4), pms=5)
        cost = []
        for eco in (0, 1):
            e = X.emu()
            X.load(e, 0, v)
            e.w32(e.sym['gd_eco'], eco)
            e.w8(e.sym['dr_trig'], 1)
            e.w32(e.sym['dx_gate'], 1)
            e.count_instructions('dx_fill', RET, stack=[0, X.STEP1, X.DX])
            cost.append(max(e.count_instructions('dx_fill', RET, stack=[0, X.STEP1, X.DX]) for _ in range(3)))
        if os.environ.get('VA_TEST_VERBOSE'):
            print('\n  DX: %d at 48 kHz, %d at 32 kHz' % tuple(cost))
        self.assertLess(cost[1], 0.88 * cost[0])


if __name__ == '__main__':
    unittest.main()


class TRateLow(unittest.TestCase):
    """The guard's lower rate for the 96 kHz renders: VA at 32 kHz (va_eco_out), PLAITS' WSHP, FM and PD at 48
    kHz (mi_half_out). The same pitch and level, no click when the rate changes, cheaper; PLAITS' other engines are
    never slowed."""
    @staticmethod
    def peak(x, lo=50, hi=4000, fs=96000):
        x = (x - x.mean()) * np.hanning(len(x))
        s = np.abs(np.fft.rfft(x, 1 << 19))
        f = np.fft.rfftfreq(1 << 19, 1 / fs)
        m = (f > lo) & (f < hi)
        k = np.flatnonzero(m)[np.argmax(s[m])]
        a, b, c = np.log(s[k - 1:k + 2] + 1e-9)
        return float(f[k] + (a - c) / (2 * (a - 2 * b + c)) * (f[1] - f[0]))

    @staticmethod
    def lowpass(x):
        """what the stock decimator keeps: below ~12 kHz (a moving average over 4 samples at 96 kHz)"""
        return np.convolve(x, np.ones(4) / 4, mode='same')

    # ---- VA ----
    def va(self, eco, words, n=200, switch=None, step=0x10000):
        import test_va as V
        e = V.emu()
        V.set_va_words(e, 0, *words)
        e.run('va_params', regs={D[2]: 0, A[2]: V.td(0)})
        out = []
        for blk in range(n):
            on = eco if switch is None or blk < switch else 1 - eco
            e.w32(e.sym['gd_eco'], on)
            e.run('va_fill', stack=[0, step])
            out += [e.rs32(e.sym['sampler_buf'] + 32 + 4 * i) >> 15 for i in range(64)]
        return np.array(out, dtype=float), e

    WORDS = {'saw+saw': (0, 0, 70 << 8, 64 << 8), 'sqr+tri': (64 << 8, 127 << 8, 90 << 8, 64 << 8),
             'saw alone': (0, 0, 64 << 8, 0)}

    def test_va_same_pitch_and_level(self):
        for name, w in self.WORDS.items():
            for step in (0x10000, 0x30000):
                a, _ = self.va(0, w, step=step)
                b, _ = self.va(1, w, step=step)
                fa, fb = self.peak(a[6400:]), self.peak(b[6400:])
                self.assertLess(abs(1200 * np.log2(fb / fa)), 3, (name, step))
                la, lb = self.lowpass(a[6400:]), self.lowpass(b[6400:])
                db = 20 * np.log10(np.sqrt((lb ** 2).mean()) / np.sqrt((la ** 2).mean()))
                self.assertLess(abs(db), 1.0, (name, step, db))

    def test_va_no_click_either_way(self):
        for name, w in self.WORDS.items():
            for eco in (0, 1):
                x, _ = self.va(eco, w, n=300, switch=150)
                x = self.lowpass(x)
                self.assertLess(TRate32.jump(x, 150 * 64), 1.5, (name, eco))

    def test_va_cheaper(self):
        import test_va as V
        for name, w in self.WORDS.items():
            cost = []
            for eco in (0, 1):
                e = V.emu()
                V.set_va_words(e, 0, *w)
                e.run('va_params', regs={D[2]: 0, A[2]: V.td(0)})
                e.w32(e.sym['gd_eco'], eco)
                cost.append(max(e.count_instructions('va_fill', RET, stack=[0, 0x10000]) for _ in range(4)))
            if os.environ.get('VA_TEST_VERBOSE'):
                print('\n  VA %s: %d at 96 kHz, %d at 32 kHz' % (name, *cost))
            self.assertLess(cost[1], 0.75 * cost[0], name)

    # ---- PLAITS ----
    ENG = {0: 'WSHP', 1: 'FM', 4: 'PD'}     # (CHIP is cheaper than the spreading)

    def mi(self, eng, eco, n=200, switch=None, dial=(16384, 12000, 8000)):
        import test_plaits as P
        e = P.emu()
        P.dials(e, 0, eng, *dial)
        e.w8(e.sym['dr_trig'], 1)
        out = []
        for blk in range(n):
            on = eco if switch is None or blk < switch else 1 - eco
            e.w32(e.sym['gd_eco'], on)
            e.run('mi_fill', stack=[0, P.STEP1, P.MI])
            out += [e.rs32(e.sym['sampler_buf'] + 32 + 4 * i) >> 15 for i in range(64)]
        return np.array(out, dtype=float), e

    def test_plaits_same_pitch_and_level(self):
        for eng, name in self.ENG.items():
            a, _ = self.mi(eng, 0)
            b, _ = self.mi(eng, 1)
            fa, fb = self.peak(a[6400:]), self.peak(b[6400:])
            self.assertLess(abs(1200 * np.log2(fb / fa)), 3, name)
            la, lb = self.lowpass(a[6400:]), self.lowpass(b[6400:])
            db = 20 * np.log10(np.sqrt((lb ** 2).mean()) / np.sqrt((la ** 2).mean()))
            self.assertLess(abs(db), 1.5, (name, db))

    def test_plaits_no_click_either_way(self):
        for eng, name in self.ENG.items():
            if eng == 5:
                continue                     # CHIP: a hard square, every edge is a "click"
            for eco in (0, 1):
                x, _ = self.mi(eng, eco, n=300, switch=150)
                self.assertLess(TRate32.jump(self.lowpass(x), 150 * 64), 1.5, (name, eco))

    def test_plaits_cheaper_and_others_untouched(self):
        import test_plaits as P
        for eng in range(10):
            cost = []
            outs = []
            for eco in (0, 1):
                e = P.emu()
                P.dials(e, 0, eng, 16384, 12000, 8000)
                e.w8(e.sym['dr_trig'], 1)
                e.w32(e.sym['gd_eco'], eco)
                cost.append(max(e.count_instructions('mi_fill', RET, stack=[0, P.STEP1, P.MI]) for _ in range(4)))
                outs.append([e.r32(e.sym['sampler_buf'] + 32 + 4 * i) for i in range(64)])
            if os.environ.get('VA_TEST_VERBOSE'):
                print('\n  PLAITS engine %d: %d at its rate, %d slowed' % (eng, *cost))
            if eng in self.ENG:
                self.assertLess(cost[1], 0.65 * cost[0], eng)
            else:
                self.assertEqual(outs[0], outs[1], eng)       # the 48 kHz engines are left as they are

    def test_guard_slows_va_and_plaits_96k_engines_only(self):
        e = Emu()
        s = e.sym
        for t, m in enumerate([VA, PLAITS, PLAITS, DRUM, 0, 6]):
            e.w32(s['trk_mach'] + 4 * t, m)
        e.w32(s['mi_eng'] + 4, 1)            # FM: may
        e.w32(s['mi_eng'] + 8, 7)            # MODL: already 48 kHz
        got = []
        for t in range(6):
            e.run('gb_slow', regs={D[4]: t})
            got.append(e.d(0))
        self.assertEqual(got, [1, 1, 0, 0, 0, 0])
