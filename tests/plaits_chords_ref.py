#!/usr/bin/env python3
"""A floating-point model of Mutable Instruments Plaits' chord engine, for tests/test_achord.py to hold ACHORD's
fixed-point port (src/achord/achord.c) against: ChordEngine::Render (plaits/dsp/engine/chord_engine.cc),
ChordBank::ComputeChordInversion (plaits/dsp/chords/chord_bank.cc), StringSynthOscillator and WavetableOscillator
(plaits/dsp/oscillator/), transcribed line by line into Python.

Plaits is Copyright 2016 Emilie Gillet, under the MIT licence:

    Permission is hereby granted, free of charge, to any person obtaining a copy of this software and associated
    documentation files (the "Software"), to deal in the Software without restriction, including without limitation
    the rights to use, copy, modify, merge, publish, distribute, sublicense, and/or sell copies of the Software, and
    to permit persons to whom the Software is furnished to do so, subject to the following conditions:

    The above copyright notice and this permission notice shall be included in all copies or substantial portions of
    the Software.

    THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO
    THE WARRANTIES OF MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
    AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER LIABILITY, WHETHER IN AN ACTION OF
    CONTRACT, TORT OR OTHERWISE, ARISING FROM, OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS
    IN THE SOFTWARE.

The differences from Plaits are ACHORD's, so that the two can be compared sample for sample: a block is 32 samples
at 48 kHz and its parameters hold through it (Plaits ramps them over its 12), MORPH and TIMBRE are smoothed by a
quarter a block (Plaits' 0.1 a 12-sample block), and a wavetable voice starting reads from where its phase stands
(Plaits' first sample after boot starts from 0).
"""
import math, os

REPO = os.path.join(os.path.dirname(os.path.abspath(__file__)), '..')

REGISTRATIONS = [
    [0.0, 1.0, 0.0, 0.0, 0.0, 0.0], [1.0, 0.0, 0.0, 0.0, 0.0, 0.0], [0.5, 0.0, 0.5, 0.0, 0.0, 0.0],
    [0.33, 0.0, 0.33, 0.0, 0.33, 0.0], [0.33, 0.0, 0.0, 0.33, 0.0, 0.33], [0.5, 0.0, 0.0, 0.0, 0.0, 0.5],
    [0.0, 0.5, 0.0, 0.0, 0.0, 0.5], [0.0, 0.1, 0.1, 0.0, 0.2, 0.6]]
FADE = [0.55, 0.47, 0.49, 0.51, 0.53]
CHORDS = [[0.0, 0.01, 11.99, 12.0], [0.0, 7.0, 7.01, 12.0], [0.0, 5.0, 7.0, 12.0], [0.0, 3.0, 7.0, 12.0],
          [0.0, 3.0, 7.0, 10.0], [0.0, 3.0, 10.0, 14.0], [0.0, 3.0, 10.0, 17.0], [0.0, 2.0, 9.0, 16.0],
          [0.0, 4.0, 11.0, 14.0], [0.0, 4.0, 7.0, 11.0], [0.0, 4.0, 7.0, 12.0]]


def waves():
    vals = []
    for line in open(os.path.join(REPO, 'tools', 'data', 'plaits_chord_waves.txt')):
        if not line.startswith('#'):
            vals += [int(x) for x in line.split()]
    return [vals[i * 132:(i + 1) * 132] for i in range(15)]


WAVES = waves()


def blep_this(t):
    return 0.5 * t * t


def blep_next(t):
    t = 1.0 - t
    return -0.5 * t * t


class StringSynth:
    def __init__(self, phase=0.0):
        self.phase, self.next_sample, self.segment = phase, 0.0, int(phase)

    def render(self, frequency, unshifted, gain, out):
        frequency *= 8.0
        shift = 0
        while frequency > 0.5:
            shift += 2
            frequency *= 0.5
        if shift >= 8:
            return
        reg = [0.0] * shift + list(unshifted[:7 - shift])
        g8 = (reg[0] + 2.0 * reg[1]) * gain
        g4 = (reg[2] - reg[1] + 2.0 * reg[3]) * gain
        g2 = (reg[4] - reg[3] + 2.0 * reg[5]) * gain
        g1 = (reg[6] - reg[5]) * gain
        phase, next_sample, segment = self.phase, self.next_sample, self.segment
        for i in range(len(out)):
            this_sample = next_sample
            next_sample = 0.0
            phase += frequency
            next_segment = int(phase)
            if next_segment != segment:
                disc = 0.0
                if next_segment == 8:
                    phase -= 8.0
                    next_segment -= 8
                    disc -= g8
                if next_segment & 3 == 0:
                    disc -= g4
                if next_segment & 1 == 0:
                    disc -= g2
                disc -= g1
                if disc != 0.0:
                    t = (phase - next_segment) / frequency
                    this_sample += blep_this(t) * disc
                    next_sample += blep_next(t) * disc
            segment = next_segment
            next_sample += (phase - 4.0) * g8 * 0.125
            next_sample += (phase - float(segment & 4) - 2.0) * g4 * 0.25
            next_sample += (phase - float(segment & 6) - 1.0) * g2 * 0.5
            next_sample += (phase - float(segment & 7) - 0.5) * g1
            out[i] += 2.0 * this_sample
        self.phase, self.next_sample, self.segment = phase, next_sample, segment


class Wavetable:
    def __init__(self, phase=0.0):
        self.phase, self.lp, self.dlp, self.prev, self.on = phase, 0.0, 0.0, 0.0, False

    @staticmethod
    def read(table, phase):
        p = phase * 128.0
        pi = int(p)
        pf = p - pi
        return table[pi] + (table[pi + 1] - table[pi]) * pf

    def render(self, frequency, amplitude, table, out):
        frequency = min(max(frequency, 1e-7), 0.25)
        amplitude *= 1.0 - 2.0 * frequency
        amplitude *= 1.0 / (frequency * 131072.0)
        if not self.on:
            self.prev, self.lp, self.dlp, self.on = self.read(table, self.phase), 0.0, 0.0, True
        cutoff = min(128.0 * frequency, 1.0)
        lp, dlp, prev, phase = self.lp, self.dlp, self.prev, self.phase
        for i in range(len(out)):
            phase += frequency
            if phase >= 1.0:
                phase -= 1.0
            s = self.read(table, phase)
            dlp += cutoff * ((s - prev) - dlp)
            prev = s
            lp += cutoff * (dlp - lp)
            out[i] += amplitude * lp
        self.lp, self.dlp, self.prev, self.phase = lp, dlp, prev, phase


class ChordEngine:
    """phases: the ten oscillators' (divide-down 0..4, then wavetable 0..4) as ACHORD keeps them, 2^32 a cycle"""
    def __init__(self, phases, morph, timbre):
        self.dd = [StringSynth(phases[k] / 2 ** 32 * 8.0) for k in range(5)]
        self.wt = [Wavetable(phases[5 + k] / 2 ** 32) for k in range(5)]
        self.morph_lp, self.timbre_lp = morph, timbre
        self.wave = None

    @staticmethod
    def inversion(inversion, base):
        inversion *= 20.0
        ii = min(int(inversion), 19)
        fr = inversion - ii
        rotations, rotated = ii // 4, ii % 4
        ratios, amps = [0.0] * 5, [0.0] * 5
        for i in range(4):
            tr = 0.25 * (1 << ((3 + ii - i) // 4))
            tv = (i - rotations + 5) % 5
            pv = (tv - 1 + 5) % 5
            if i == rotated:
                ratios[tv] = base[i] * tr
                ratios[pv] = ratios[tv] * 2.0
                amps[pv] = 0.25 * fr
                amps[tv] = 0.25 * (1.0 - fr)
            elif i < rotated:
                ratios[pv] = base[i] * tr
                amps[pv] = 0.25
            else:
                ratios[tv] = base[i] * tr
                amps[tv] = 0.25
        return ratios, amps

    def block(self, note, morph, timbre, semis, n=32, fs=48000.0):
        """one block: note (MIDI, may be fractional), morph and timbre (0..1), the chord's four notes in semitones
        over it -> n samples (about +-1)"""
        self.morph_lp += (morph - self.morph_lp) * 0.25
        self.timbre_lp += (timbre - self.timbre_lp) * 0.25
        m, t = self.morph_lp, self.timbre_lp
        reg = max(1.0 - m * 2.15, 0.0) * (8 - 1.001)
        ri = int(reg)
        rf = reg - ri
        harm = [REGISTRATIONS[ri][i] + (REGISTRATIONS[ri + 1][i] - REGISTRATIONS[ri][i]) * rf for i in range(6)]
        harm += [0.0, 0.0]
        base = [2 ** (s / 12) for s in semis]
        ratios, amps = self.inversion(t, base)
        out = [0.0] * n
        f0 = 440.0 * 2 ** ((note - 69) / 12) / fs * 0.998
        waveform = max((m - 0.535) * 2.15, 0.0) * (15 - 1.0001)
        wi = int(waveform)
        wf = waveform - wi
        table = [a + (b - a) * wf for a, b in zip(WAVES[wi], WAVES[wi + 1])]
        for k in range(5):
            wt_amount = min(max(50.0 * (m - FADE[k]), 0.0), 1.0)
            dd_amount = 1.0 - wt_amount
            nf = f0 * ratios[k]
            dd_amount *= min(max(4.0 - nf * 32.0, 0.0), 1.0)
            if wt_amount:
                self.wt[k].render(nf * 1.004, amps[k] * wt_amount, table, out)
            else:
                self.wt[k].on = False
            if dd_amount:
                self.dd[k].render(nf, harm, amps[k] * dd_amount, out)
        return out
