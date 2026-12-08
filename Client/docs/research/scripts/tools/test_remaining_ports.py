#!/usr/bin/env python3
"""Tests for remaining_ports.py.

    python3 -I Client/docs/research/scripts/tools/test_remaining_ports.py
"""
import os
import sys
import unittest

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import remaining_ports as R  # noqa: E402


def row(address, size, wave='CL7', state='not-started', cls='game', purpose='does something'):
    return {'address': address, 'size_bytes': str(size), 'name': 'FUN_' + address, 'classification': cls,
            'primary_wave': wave, 'purpose': purpose, 'implementation_state': state, 'next_action': 'port it'}


class RemainingPorts(unittest.TestCase):
    def test_lists_only_game_functions_not_implemented(self):
        rows = [row('00000001', 10, state=s) for s in ('not-started', 'partial', 'unknown')]
        rows += [row('00000002', 10, state='implemented'), row('00000003', 10, state='not-applicable')]
        rows += [row('00000004', 10, cls=c) for c in ('library', 'thunk', 'excluded')]
        summary = R.summarize(rows)
        self.assertEqual(summary.left_functions, 3)
        self.assertEqual(summary.left_bytes, 30)
        self.assertEqual(summary.game_bytes, 50)

    def test_dead_code_goes_to_its_own_section(self):
        rows = [row('00000001', 10), row('00000002', 7, purpose='código muerto: nadie la llama')]
        summary = R.summarize(rows)
        self.assertEqual([r['address'] for r in summary.dead], ['00000002'])
        self.assertEqual(sum(len(v) for v in summary.waves.values()), 1)
        self.assertEqual(summary.left_functions, 2)

    def test_groups_by_wave_largest_first(self):
        rows = [row('00000001', 10, wave='CL1'), row('00000002', 5, wave='CL2'), row('00000003', 20, wave='CL2')]
        summary = R.summarize(rows)
        self.assertEqual(list(summary.waves), ['CL2', 'CL1'])
        text = R.render(summary)
        self.assertIn('CL2: 2 functions, 25 bytes', text)
        self.assertLess(text.index('CL2: 2'), text.index('CL1: 1'))


if __name__ == '__main__':
    unittest.main()
