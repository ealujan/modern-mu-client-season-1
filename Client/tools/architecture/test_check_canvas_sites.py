"""Tests for check_canvas_sites.py on small made-up sources.

    python3 -I -m unittest discover -s Client/tools/architecture -p 'test_check_canvas_sites.py' -v
"""
import contextlib
import io
import pathlib
import tempfile
import unittest

import check_canvas_sites

HEADER = 'file\tfunction\tcanvas\taddress\tnote\n'


class CheckCanvasSitesTest(unittest.TestCase):
    def setUp(self):
        temporary = tempfile.TemporaryDirectory()
        self.addCleanup(temporary.cleanup)
        self.root = pathlib.Path(temporary.name)
        self.src = self.root / 'src'
        self.table = self.root / 'canvas-sites.tsv'

    def write(self, relative, text):
        path = self.src / relative
        path.parent.mkdir(parents=True, exist_ok=True)
        path.write_text(text, encoding='utf-8')

    def run_check(self, rows):
        self.table.write_text(HEADER + ''.join('\t'.join(row) + '\n' for row in rows), encoding='utf-8')
        output = io.StringIO()
        with contextlib.redirect_stdout(output):
            code = check_canvas_sites.main(['--src', str(self.src), '--table', str(self.table)])
        return code, output.getvalue()

    def test_a_drawing_function_without_a_row_is_unlisted(self):
        self.write('game/Hud/Bar.cpp', 'void DrawTheBar(Render::SpriteBatch& sprites)\n{\n    sprites.Quad(quad);\n}\n')
        code, output = self.run_check([])
        self.assertEqual(code, 1)
        self.assertIn('UNLISTED game/Hud/Bar.cpp::DrawTheBar', output)

    def test_a_listed_drawing_function_passes(self):
        self.write('game/Hud/Bar.cpp', 'void DrawTheBar(Frame& frame)\n{\n    frame.context.text.Draw(1, 2, "a", style);\n'
                                       '    sprites->ColorQuad(0.0f, 0.0f, 1.0f, 1.0f);\n}\n')
        code, output = self.run_check([('game/Hud/Bar.cpp', 'DrawTheBar', 'center', '0x5a9290', 'the bottom bar')])
        self.assertEqual((code, output), (0, ''))

    def test_the_game_hud_is_a_canvas(self):
        self.write('game/Hud/Bar.cpp', 'void DrawTheBar(Render::SpriteBatch& sprites)\n{\n    sprites.Quad(quad);\n}\n')
        code, output = self.run_check([('game/Hud/Bar.cpp', 'DrawTheBar', 'hud', '0x5a9290', 'the bottom bar')])
        self.assertEqual((code, output), (0, ''))

    def test_the_top_variants_are_canvases(self):
        self.write('game/Hud/Top.cpp', 'void DrawTheName(Render::SpriteBatch& sprites)\n{\n    sprites.Quad(quad);\n}\n'
                                       'void DrawTheIcons(Render::SpriteBatch& sprites)\n{\n    sprites.Quad(quad);\n}\n'
                                       'void DrawTheRaven(Render::SpriteBatch& sprites)\n{\n    sprites.Quad(quad);\n}\n')
        code, output = self.run_check([('game/Hud/Top.cpp', 'DrawTheName', 'hud-top', '0x5bbcf1', 'the name'),
                                       ('game/Hud/Top.cpp', 'DrawTheIcons', 'left-top', '0x42a660', 'the icons'),
                                       ('game/Hud/Top.cpp', 'DrawTheRaven', 'right-top', '0x4182e0', 'the raven')])
        self.assertEqual((code, output), (0, ''))

    def test_a_row_whose_function_is_gone_is_stale(self):
        self.write('game/Hud/Bar.cpp', 'void StepTheBar()\n{\n    Step();\n}\n')
        code, output = self.run_check([('game/Hud/Bar.cpp', 'DrawTheBar', 'center', '0x5a9290', 'the bottom bar')])
        self.assertEqual(code, 1)
        self.assertIn('STALE game/Hud/Bar.cpp::DrawTheBar', output)

    def test_scaled_quads_draw_and_comments_do_not(self):
        self.write('game/Hud/Bar.cpp', 'auto Piece()\n{\n    return Render::ScaledQuad(slot, 0, 0, 1, 1);\n}\n'
                                       'void Quiet()\n{\n    // sprites.Quad(quad);\n}\n')
        code, output = self.run_check([])
        self.assertEqual(code, 1)
        self.assertEqual(output.splitlines()[0], 'UNLISTED game/Hud/Bar.cpp::Piece')
        self.assertNotIn('Quiet', output)

    def test_only_the_game_is_read(self):
        self.write('game/Hud/Bar.cpp', 'void StepTheBar()\n{\n}\n')
        self.write('engine/Render/SpriteBatch.cpp', 'void SpriteBatch::Fill()\n{\n    sprites.Quad(quad);\n}\n')
        self.assertEqual(self.run_check([]), (0, ''))

    def test_a_row_needs_a_known_canvas_an_address_a_note_and_one_line(self):
        self.write('game/Hud/Bar.cpp', 'void DrawTheBar()\n{\n    sprites.Quad(quad);\n}\n')
        row = ('game/Hud/Bar.cpp', 'DrawTheBar', 'world', '', 'the bottom bar')
        code, output = self.run_check([row, row])
        self.assertEqual(code, 1)
        self.assertIn("BAD game/Hud/Bar.cpp::DrawTheBar: the canvas must be one of", output)
        self.assertIn('BAD game/Hud/Bar.cpp::DrawTheBar: it needs an address and a note', output)
        self.assertIn('BAD game/Hud/Bar.cpp::DrawTheBar: listed twice', output)

    def test_wrong_columns_fail(self):
        self.write('game/Hud/Bar.cpp', '')
        self.table.write_text('file\tfunction\n', encoding='utf-8')
        output = io.StringIO()
        with contextlib.redirect_stdout(output):
            code = check_canvas_sites.main(['--src', str(self.src), '--table', str(self.table)])
        self.assertEqual(code, 1)
        self.assertIn('the columns must be', output.getvalue())


if __name__ == '__main__':
    unittest.main()
