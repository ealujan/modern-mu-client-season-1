"""Tests for check_repeated_functions.py on small made-up sources.

    python3 -I -m unittest discover -s Client/tools/architecture -p 'test_check_repeated_functions.py' -v
"""
import contextlib
import io
import pathlib
import tempfile
import unittest

import check_repeated_functions

TRIM = 'std::string_view Trim(std::string_view text)\n{\n    return text.substr(1);\n}\n'


class CopiesTest(unittest.TestCase):
    def copies(self, exceptions=frozenset(), **sources):
        found = check_repeated_functions.copies_in({f'{name}.cpp': text for name, text in sources.items()}, exceptions)
        return [sorted((one.file, one.name) for one in copies.where) for copies in found]

    def test_the_same_function_in_two_files_is_a_copy(self):
        self.assertEqual(self.copies(A=TRIM, B=TRIM), [[('A.cpp', 'Trim'), ('B.cpp', 'Trim')]])

    def test_a_comment_a_specifier_another_name_or_a_namespace_does_not_hide_a_copy(self):
        disguised = ('namespace Client::Text\n{\n// Why.\n[[nodiscard]] constexpr std::string_view Cut(\n'
                     '    std::string_view text)\n{\n    return Text::text.substr(1); // From the second.\n}\n}\n')
        self.assertEqual(self.copies(A=TRIM, B=disguised), [[('A.cpp', 'Trim'), ('B.cpp', 'Cut')]])

    def test_another_body_type_or_scope_is_another_function(self):
        self.assertEqual(self.copies(A=TRIM, B=TRIM.replace('1', '2')), [])
        self.assertEqual(self.copies(A=TRIM, B=TRIM.replace('(std::string_view text)', '(const std::string& text)')), [])
        self.assertEqual(self.copies(A=TRIM.replace('1', '"a"'), B=TRIM.replace('1', '"b"')), [])
        self.assertEqual(self.copies(A=TRIM.replace('1', "'a'"), B=TRIM.replace('1', "'b'")), [])
        self.assertEqual(self.copies(A='bool IsOpen(Kind kind)\n{\n    return kind == Door::Open;\n}\n',
                                     B='bool IsOpen(Kind kind)\n{\n    return kind == Shop::Open;\n}\n'), [])

    def test_a_body_that_names_what_the_function_is_called_is_its_own(self):
        play = 'void {0}(Player& player)\n{{\n    player.{0}();\n}}\n'
        self.assertEqual(self.copies(A=play.format('Play'), B=play.format('Stop')), [])

    def test_members_are_not_compared(self):
        member = 'void {}::Close()\n{{\n    m_layers.reset();\n}}\n'
        self.assertEqual(self.copies(A=member.format('Party'), B=member.format('Pets')), [])

    def test_a_listed_copy_does_not_count(self):
        self.assertEqual(self.copies(exceptions={('B.cpp', 'Trim')}, A=TRIM, B=TRIM), [])

    def test_the_group_that_saves_the_most_lines_comes_first(self):
        short = 'int One()\n{\n    return 1;\n}\n'
        long = 'int Two()\n{\n    Step();\n    return 2;\n}\n'
        self.assertEqual(self.copies(A=short + '\n' + long, B=short + '\n' + long)[0][0], ('A.cpp', 'Two'))


class MainTest(unittest.TestCase):
    def run_on(self, sources, exceptions=''):
        with tempfile.TemporaryDirectory() as folder:
            root = pathlib.Path(folder)
            for name, text in sources.items():
                (root / 'src').mkdir(exist_ok=True)
                (root / 'src' / name).write_text(text, encoding='utf-8')
            table = root / 'exceptions.tsv'
            table.write_text('file\tfunction\twhy\n' + exceptions, encoding='utf-8')
            printed = io.StringIO()
            with contextlib.redirect_stdout(printed):
                code = check_repeated_functions.main(['--src', str(root / 'src'), '--exceptions', str(table)])
            return code, printed.getvalue()

    def test_a_copy_fails_and_says_where(self):
        code, printed = self.run_on({'A.cpp': TRIM, 'B.cpp': TRIM})
        self.assertEqual(code, 1)
        self.assertIn('Trim: A.cpp:1, B.cpp:1', printed)

    def test_no_copies_pass(self):
        self.assertEqual(self.run_on({'A.cpp': TRIM})[0], 0)

    def test_an_exception_that_names_no_function_fails(self):
        code, printed = self.run_on({'A.cpp': TRIM}, 'A.cpp\tGone\twhy\n')
        self.assertEqual(code, 1)
        self.assertIn('A.cpp Gone', printed)


if __name__ == '__main__':
    unittest.main()
