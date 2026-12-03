"""Tests for check_comment_language.py on small made-up source trees.

    python3 -I -m unittest discover -s Client/tools/architecture -p 'test_check_comment_language.py' -v
"""
import pathlib
import tempfile
import unittest

import check_comment_language
from scratch_repo import run_main

SOURCE = 'Client/src/World/Wave.cpp'


class SpanishLinesTest(unittest.TestCase):
    def assert_lines(self, text, lines):
        self.assertEqual(check_comment_language.spanish_lines(text), lines, text)

    def test_an_accented_vowel_in_a_comment_fails_on_its_line(self):
        self.assert_lines('int a = 0;\n// The wave moves.\n// La ola se mueve después.\n', [3])

    def test_each_spanish_character_fails(self):
        for character in 'ñÑáéíóúÁÉÍÓÚüÜ¿¡':
            self.assert_lines(f'// Text {character} text.\n', [1])

    def test_an_english_comment_passes(self):
        self.assert_lines('// The wave moves one cell per step (0x4d3200).\nint a = 0; // and stops at the edge\n', [])

    def test_a_trailing_comment_fails_on_its_line(self):
        self.assert_lines('int a = 0;\nint b = 1; // el último\n', [2])

    def test_a_block_comment_fails_on_the_line_of_the_character(self):
        self.assert_lines('/* The wave\n * moves\n * después.\n */\nint a = 0;\n', [3])

    def test_a_string_or_character_literal_is_not_read(self):
        self.assert_lines('const char* text = "el último"; // a text\nconst char letter = \'ñ\';\n', [])

    def test_a_title_after_the_section_sign_passes_up_to_the_next_mark(self):
        self.assert_lines('// 06 § El paso del día: the step.\n', [])
        self.assert_lines('// 06 § El paso, el día: the step.\n', [1])

    def test_a_title_in_guillemets_or_quotes_passes(self):
        self.assert_lines('// 06 § «El personaje, vértice a vértice»: the parts.\n', [])
        self.assert_lines('// 06 § "El personaje, vértice a vértice": the parts.\n', [])
        self.assert_lines('// 04, "La entrada al mundo: la respuesta" and «La sesión».\n', [])

    def test_a_title_may_wrap_onto_the_next_comment_line(self):
        self.assert_lines('// The reply (04, "La entrada al mundo: la\n// respuesta del F3 03"), read here.\n', [])

    def test_comments_apart_are_not_read_as_one(self):
        self.assert_lines('// The reply (04, "La entrada\nint a = 0;\n// al mundo después"), read here.\n', [3])
        self.assert_lines('// The reply (04, "La entrada\n\n// al mundo después"), read here.\n', [3])

    def test_a_character_outside_the_title_fails_even_after_one(self):
        self.assert_lines('// 04, "La entrada al mundo": después.\n', [1])


class MainTest(unittest.TestCase):
    def setUp(self):
        temporary = tempfile.TemporaryDirectory()
        self.addCleanup(temporary.cleanup)
        self.root = pathlib.Path(temporary.name)

    def write(self, relative, text):
        path = self.root / relative
        path.parent.mkdir(parents=True, exist_ok=True)
        path.write_text(text, encoding='utf-8')

    def check(self):
        return run_main(check_comment_language.main, '--root', str(self.root), '--src', 'Client/src', 'Client/tests')

    def test_a_tree_in_english_passes(self):
        self.write(SOURCE, '// The wave (06 § «El paso, el día»).\nint a = 0;\n')
        code, output = self.check()
        self.assertEqual(code, 0, output)
        self.assertIn('0 comment lines with Spanish characters', output)

    def test_each_spanish_line_is_reported_with_its_file(self):
        self.write(SOURCE, '// La ola.\n// Después.\n')
        self.write('Client/tests/test_wave.cpp', 'int a = 0; // el último\n')
        self.write('Client/src/World/notes.md', 'Después.\n')
        code, output = self.check()
        self.assertEqual(code, 1, output)
        self.assertIn('Client/src/World/Wave.cpp:2: a comment in Spanish', output)
        self.assertIn('Client/tests/test_wave.cpp:1: a comment in Spanish', output)
        self.assertNotIn('notes.md', output)
        self.assertIn('2 comment lines with Spanish characters', output)


if __name__ == '__main__':
    unittest.main()
