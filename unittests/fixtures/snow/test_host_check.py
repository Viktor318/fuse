#!/usr/bin/env python3
"""Synthetic host-check verification tests; no emulator binary required.

Feeds verify() well-formed and deliberately corrupted traces so the
normal make check pass proves the host runner detects mismatches.
"""

import unittest

from host_check import parse_registers, verify


def registers(**overrides):
    base = dict(pc=0x801b, i=0x40, im=2, iff1=1, iff2=1, rows=100,
                dropped=0, sp=0xff58, af=0, bc=0, de=0, hl=0, ix=0, iy=0)
    base.update(overrides)
    return base


def rows(machine='2', screen='5', effects=('0', '1', '2'), count=30,
         start=1):
    out = []
    for n in range(count):
        effect = effects[n % len(effects)]
        out.append(dict(sequence=str(start + n), time=str(1000 + 32 * (start + n)),
                        pc='32795', i='64', r=str(n % 128), cycle='0',
                        machine=machine, refresh_page='5', contended='1',
                        screen=screen, effect=effect, line=str(n % 192),
                        column='14', pixel='0', attr='0', page=screen))
    return out


class HostCheckVerification(unittest.TestCase):

    def test_parse_registers(self):
        got = parse_registers('HC pc=123 i=64 im=2 rows=5 dropped=0 sp=1 '
                              'af=2 bc=3 de=4 hl=5 ix=6 iy=7 iff1=1 iff2=0')
        self.assertEqual(got['pc'], 123)
        self.assertEqual(got['i'], 64)
        self.assertEqual(got['iff2'], 0)

    def test_good_128_flip(self):
        mixed = rows(screen='5', count=15) + rows(screen='7', count=15,
                                                  start=16)
        verify('128-flip', registers(), mixed)

    def test_flip_missing_screen7_detected(self):
        with self.assertRaises(AssertionError):
            verify('128-flip', registers(), rows(screen='5'))

    def test_const_showing_screen7_detected(self):
        with self.assertRaises(AssertionError):
            verify('128-const', registers(), rows(screen='7'))

    def test_good_const(self):
        verify('128-const', registers(), rows())

    def test_idle_rows_detected(self):
        with self.assertRaises(AssertionError):
            verify('48-idle', registers(i=0x3F), rows())

    def test_idle_wrong_i_detected(self):
        with self.assertRaises(AssertionError):
            verify('48-idle', registers(i=0x40), [])

    def test_good_idle(self):
        verify('48-idle', registers(i=0x3F), [])

    def test_plus3_rows_detected(self):
        with self.assertRaises(AssertionError):
            verify('plus3-unsupported', registers(), rows())

    def test_good_plus3(self):
        verify('plus3-unsupported', registers(), [])

    def test_missing_duplicates_detected(self):
        with self.assertRaises(AssertionError):
            verify('48-fast', registers(), rows(machine='0', effects=('0', '1')))

    def test_contended_duplicates_detected(self):
        with self.assertRaises(AssertionError):
            verify('48-slow', registers(), rows())

    def test_good_slow(self):
        verify('48-slow', registers(), rows(effects=('0', '1')))

    def test_wrong_machine_column_detected(self):
        with self.assertRaises(AssertionError):
            verify('plus2-flip', registers(),
                   rows(machine='2', screen='5') + rows(machine='2',
                                                        screen='7', start=16))

    def test_truncated_trace_detected(self):
        with self.assertRaises(AssertionError):
            verify('48-fast', registers(dropped=17), rows(machine='0'))

    def test_equal_refresh_times_detected(self):
        bad = rows(machine='0')
        bad[5]['time'] = bad[4]['time']
        with self.assertRaises(AssertionError):
            verify('48-fast', registers(), bad)

    def test_frame_wrap_times_accepted(self):
        wrapped = rows(machine='0')
        for row in rows(machine='0', start=31):
            row['time'] = str(int(row['time']) - 50000)
            wrapped.append(row)
        verify('48-fast', registers(), wrapped)

    def test_noncontiguous_sequence_detected(self):
        bad = rows(machine='0')
        del bad[7]
        with self.assertRaises(AssertionError):
            verify('48-fast', registers(), bad)

    def test_wrong_eligible_i_detected(self):
        with self.assertRaises(AssertionError):
            verify('128-flip', registers(i=0x3F),
                   rows(screen='5') + rows(screen='7', start=16))

    def test_unknown_case_rejected(self):
        with self.assertRaises(AssertionError):
            verify('no-such-case', registers(), rows())


if __name__ == '__main__':
    unittest.main()
