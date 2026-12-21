"""Beat Repeat transitions on the assembled code, with synthetic mixer inputs.

The page manager and Master FX DSP are stubbed. Holding mfx_wet constant
lets us isolate the repeat scheduler from the independent Master FX ramp.
"""
import struct
import unittest

from va_emu import A, D, Emu, SCRATCH


PATTERN = 0x40a7887c
TEMPO = 0x40149310
CLOCK = 0x8000184c
CHANNELS = 0x80001858
WET = 1 << 16
BLOCK = 32


class TestBeatRepeat(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.emu = Emu()

    def setUp(self):
        e = self.emu
        e.reset()
        for name in ('mm_open', 'rtg_topnow', 'mfx_block', 'mfx_stream'):
            e.w16(e.sym[name], 0x4e75)  # rts
        e.w32(e.sym['mm_opened'], 1)
        e.w32(TEMPO, 120 * 120)
        e.w32(0x40a7883c, 1)  # transport playing
        e.w32(0x40a78840, 1)  # pattern step
        e.w32(PATTERN, 1)
        self.block = 0
        e.run('rtg_open')

    def key(self, code, down):
        e = self.emu
        e.w32(SCRATCH + 12, code)
        e.w32(SCRATCH + 16, int(down))
        e.run('kh_rtg', regs={A[0]: SCRATCH, D[0]: code})
        return e.d(0)

    def press(self, index):
        return self.key(16 + index, True)

    def release(self, index):
        return self.key(16 + index, False)

    def tick(self, blocks, sample=1000):
        e = self.emu
        audio = struct.pack('>i', sample << 15) * (8 * BLOCK)
        for _ in range(blocks):
            e.w32(e.sym['blk_clk'], self.block)
            e.w32(CLOCK, self.block * 28800)  # 120 BPM
            e.uc.mem_write(CHANNELS, audio)
            e.run('rtg_audio')
            for side in (0, 1):
                e.run('rtg_fxpass', regs={D[0]: side})
            self.block += 1

    def assert_repeat(self, index, msg=None):
        e = self.emu
        actual = (e.rs32(e.sym['rtg_act']), e.r32(e.sym['rtg_wet']))
        self.assertEqual(actual, (index, 0 if index == -1 else WET), msg)

    def switch_division(self, master=False, stereo=False):
        e = self.emu
        e.w32(e.sym['mfx_wet'], WET if master else 0)
        e.w32(e.sym['sx_on'], int(stereo))
        self.press(4)
        self.tick(3)
        self.assert_repeat(4)
        if stereo:
            self.assertEqual(e.r32(e.arr('rtg_wet', 6)), WET)
            e.w32(e.arr('mfx_wet', 6), WET if master else 0)
        self.release(4)
        e.w32(e.sym['sx_on'], 0)
        e.w32(PATTERN, 2)
        self.tick(3)
        self.press(9)
        self.tick(16)
        self.assert_repeat(9)
        self.assertEqual(e.r32(e.sym['mfx_wet']), WET if master else 0)
        for name in ('rtg_wet', 'mfx_wet'):
            self.assertEqual(e.r32(e.arr(name, 6)), 0)

    def test_master_fx_stays_wet(self):
        self.switch_division(master=True)

    def test_stereo_side_disappears(self):
        self.switch_division(stereo=True)

    def test_side_disappears_with_master_fx(self):
        self.switch_division(master=True, stereo=True)

    def test_pattern_modifier_passes_through_and_releases(self):
        self.assertEqual(self.press(4), 0)
        self.tick(3)
        self.assertEqual(self.key(3, True), 3)
        self.assertEqual(self.press(7), 23)
        self.assertEqual(self.release(7), 23)
        self.assertEqual(self.release(4), 20)
        self.assertEqual(self.key(3, False), 3)
        self.emu.w32(PATTERN, 2)
        self.tick(3)
        self.assert_repeat(-1)
        self.press(4)
        self.tick(4)
        self.assert_repeat(4)

    def test_reopen_after_pattern_change(self):
        e = self.emu
        self.press(4)
        self.tick(3)
        e.w32(PATTERN, 2)
        self.tick(3)
        e.w32(e.sym['rtg_on'], 0)
        self.tick(3)
        e.run('rtg_open')
        self.tick(1)
        self.assert_repeat(-1)
        self.press(9)
        self.tick(3)
        self.assert_repeat(9)

    def test_momentary_keeps_only_new_press_on_boundary(self):
        e = self.emu
        self.press(2)
        self.tick(3)
        e.w32(PATTERN, 2)
        self.tick(3)
        self.assert_repeat(-1)
        self.release(2)
        self.press(3)
        self.tick(3)
        self.assert_repeat(3)
        e.w32(PATTERN, 3)
        self.press(5)
        self.tick(5)
        self.assert_repeat(5)
        self.release(5)
        self.tick(3)
        self.assert_repeat(-1)

    def test_held_key_fallback_track_mask_and_returns(self):
        e = self.emu
        e.w32(e.sym['rtg_fx'], 1)
        e.w32(e.sym['rtg_sel'], 0x3b)  # exclude track 3
        self.press(2)
        self.tick(3)
        self.press(5)
        self.tick(5)
        self.assert_repeat(5)
        self.assertEqual(e.r32(e.arr('rtg_wet', 2)), 0)
        for i in range(12, 16):
            self.assertEqual(e.r32(e.arr('rtg_wet', i)), WET)
        self.release(5)
        self.tick(5)
        self.assert_repeat(2)
        e.w32(e.sym['rtg_on'], 0)
        self.tick(3)
        self.assert_repeat(-1)

    def test_latch_survives_a_change_while_the_page_is_open(self):
        self.emu.w32(self.emu.sym['rtg_latch'], 1)
        self.press(8)
        self.release(8)
        self.tick(3)
        self.emu.w32(PATTERN, 2)
        self.tick(3)
        self.assert_repeat(8)
        self.press(8)
        self.release(8)
        self.tick(3)
        self.assert_repeat(-1)

    def test_replay_then_dry(self):
        e = self.emu
        self.press(0)
        self.tick(47, sample=12000)  # 1/64 at 120 BPM spans 1500 samples
        self.tick(2, sample=0)
        self.assertEqual(e.r32(e.sym['rtg_len']), 1500)
        self.assertGreater(e.rs32(CHANNELS + 20 * 4), 11000 << 15)
        self.release(0)
        self.tick(3, sample=0)
        self.assertEqual(e.rs32(CHANNELS + 20 * 4), 0)

    def test_all_divisions_across_128_changes(self):
        e = self.emu
        e.w32(e.sym['mfx_wet'], WET)
        for i in range(128):
            key = i % 16
            e.w32(PATTERN, i + 2)
            e.w32(e.arr('sx_on', i % 6), i % 2)
            self.press(key)
            self.tick(5)
            self.assert_repeat(key, f'transition {i}')
            self.release(key)
            e.w32(e.arr('sx_on', i % 6), 0)
