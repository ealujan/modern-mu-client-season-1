"""Tests of check_ported_drawing.py."""
import contextlib
import io
import pathlib
import sys
import tempfile
import unittest

# Isolated script execution omits the script directory from the import path.
if sys.flags.isolated:
    sys.path.append(str(pathlib.Path(__file__).resolve().parent))

import check_ported_drawing

HEADER = 'file\twhat\taddress\twhy\n'
ROW = 'game/Hud/Sands.cpp\tthe sands\t0x5a0000\tthe world, not the interface\n'
BATCH = 'void Draw(Render::SpriteBatch& sprites);\n'


class CheckPortedDrawingTests(unittest.TestCase):
    def run_check(self, sources: dict[str, str], table: str) -> tuple[int, str]:
        with tempfile.TemporaryDirectory() as scratch:
            root = pathlib.Path(scratch)
            (root / 'src' / 'game').mkdir(parents=True)
            for name, text in sources.items():
                path = root / 'src' / name
                path.parent.mkdir(parents=True, exist_ok=True)
                path.write_text(text, encoding='utf-8')
            listed = root / 'ported-drawing.tsv'
            listed.write_text(table, encoding='utf-8')
            out = io.StringIO()
            with contextlib.redirect_stdout(out):
                code = check_ported_drawing.main(['--src', str(root / 'src'), '--table', str(listed)])
            return code, out.getvalue()

    def test_an_unlisted_file_fails(self):
        code, out = self.run_check({'game/Hud/Window.cpp': BATCH}, HEADER)

        self.assertEqual(code, 1)
        self.assertIn('UNLISTED game/Hud/Window.cpp', out)

    def test_the_text_drawer_is_found_too(self):
        code, out = self.run_check({'game/Hud/Window.h': 'Render::Frame::ITextDrawer& text;\n'}, HEADER)

        self.assertEqual(code, 1)
        self.assertIn('UNLISTED game/Hud/Window.h', out)

    def test_a_draw_through_a_context_is_found(self):
        source = 'void F(GameHudContext& context) { Ui::DrawNumber(context.sprites, 1); }\n'
        code, out = self.run_check({'game/Hud/Window.cpp': source}, HEADER)

        self.assertEqual(code, 1)
        self.assertIn('UNLISTED game/Hud/Window.cpp', out)

    def test_a_draw_through_a_canvas_is_found(self):
        for call in ('canvas.sprites.ColorQuad(0, 0, 1, 1);', 'canvas.text.Draw(0, 0, "x", style);'):
            code, out = self.run_check({'game/Scenes/Window.cpp': f'void F() {{ {call} }}\n'}, HEADER)

            self.assertEqual(code, 1, call)
            self.assertIn('UNLISTED game/Scenes/Window.cpp', out)

    def test_leaving_the_batch_state_passes(self):
        source = 'void F(GameHudContext& context) { context.sprites.SetColor({}); }\n'

        self.assertEqual(self.run_check({'game/Hud/Window.cpp': source}, HEADER), (0, ''))

    def test_an_address_outside_the_code_is_bad(self):
        for address in ('0xff947b', '0x723c18', '0x76bd1d', '5a0000'):
            row = f'game/Hud/Sands.cpp\tthe sands\t{address}\tthe world\n'
            code, out = self.run_check({'game/Hud/Sands.cpp': BATCH}, HEADER + row)

            self.assertEqual(code, 1, address)
            self.assertIn('BAD game/Hud/Sands.cpp', out)

    def test_a_row_whose_file_names_neither_is_stale(self):
        code, out = self.run_check({'game/Hud/Sands.cpp': 'int x;\n'}, HEADER + ROW)

        self.assertEqual(code, 1)
        self.assertIn('STALE game/Hud/Sands.cpp', out)

    def test_a_row_without_address_or_reason_is_bad(self):
        for row in ('game/Hud/Sands.cpp\tthe sands\t\tthe world\n', 'game/Hud/Sands.cpp\tthe sands\t0x5a0000\t \n'):
            code, out = self.run_check({'game/Hud/Sands.cpp': BATCH}, HEADER + row)

            self.assertEqual(code, 1)
            self.assertIn('BAD game/Hud/Sands.cpp', out)

    def test_a_file_listed_twice_is_bad(self):
        code, out = self.run_check({'game/Hud/Sands.cpp': BATCH}, HEADER + ROW + ROW)

        self.assertEqual(code, 1)
        self.assertIn('BAD game/Hud/Sands.cpp', out)

    def test_a_name_only_in_a_comment_or_an_include_passes(self):
        source = '// SpriteBatch\n/* ITextDrawer */\n#include "Render/SpriteBatch.h"\n'

        self.assertEqual(self.run_check({'game/Hud/Window.cpp': source}, HEADER), (0, ''))

    def test_the_text_measure_alone_passes(self):
        source = 'void Fill(const Render::Frame::ITextMeasure& measure);\n'

        self.assertEqual(self.run_check({'game/Hud/Window.cpp': source}, HEADER), (0, ''))

    def test_what_is_outside_the_game_passes(self):
        self.assertEqual(self.run_check({'engine/Render/SpriteBatch.h': BATCH}, HEADER), (0, ''))

    def test_a_clean_tree_passes(self):
        self.assertEqual(self.run_check({'game/Hud/Sands.cpp': BATCH}, HEADER + ROW), (0, ''))


if __name__ == '__main__':
    unittest.main()
