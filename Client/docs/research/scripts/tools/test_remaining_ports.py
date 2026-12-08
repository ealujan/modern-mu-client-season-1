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
    def test_never_cited_lists_not_started_and_unknown(self):
        rows = [row('00000001', 10, state='not-started'), row('00000002', 10, state='unknown')]
        rows += [row('00000003', 10, state=s) for s in ('implemented', 'not-applicable', 'partial')]
        rows += [row('00000004', 10, cls=c) for c in ('library', 'thunk', 'excluded')]
        summary = R.summarize(rows)
        listed = [r['address'] for v in summary.never_cited.values() for r in v]
        self.assertEqual(sorted(listed), ['00000001', '00000002'])
        self.assertEqual(summary.never_cited_functions, 2)
        self.assertEqual(summary.never_cited_bytes, 20)
        self.assertEqual(summary.game_bytes, 50)
        text = R.render(summary)
        self.assertIn('## Never cited', text)
        self.assertNotIn('Probably dead', text)

    def test_partial_goes_to_cut_branches(self):
        rows = [row('00000001', 10, state='partial'), row('00000002', 7, state='not-started')]
        summary = R.summarize(rows)
        self.assertEqual([r['address'] for v in summary.cut_branches.values() for r in v], ['00000001'])
        self.assertEqual([r['address'] for v in summary.never_cited.values() for r in v], ['00000002'])
        self.assertEqual((summary.cut_functions, summary.cut_bytes), (1, 10))
        self.assertIn('## Ported with cut branches', R.render(summary))

    def test_dead_code_is_counted_not_listed(self):
        dead = row('00000001', 7, state='not-applicable', purpose='código muerto: nadie la llama')
        other = row('00000002', 5, state='not-applicable', purpose='engine glue')
        summary = R.summarize([dead, other])
        self.assertEqual((summary.dead_functions, summary.dead_bytes), (1, 7))
        text = R.render(summary)
        self.assertNotIn('00000001', text)
        self.assertNotIn('00000002', text)

    def test_groups_by_wave_largest_first(self):
        for state, attr in (('not-started', 'never_cited'), ('partial', 'cut_branches')):
            rows = [row('00000001', 10, wave='CL1', state=state), row('00000002', 5, wave='CL2', state=state),
                    row('00000003', 20, wave='CL2', state=state)]
            summary = R.summarize(rows)
            self.assertEqual(list(getattr(summary, attr)), ['CL2', 'CL1'])
            text = R.render(summary)
            self.assertIn('CL2: 2 functions, 25 bytes', text)
            self.assertLess(text.index('CL2: 2'), text.index('CL1: 1'))


if __name__ == '__main__':
    unittest.main()
