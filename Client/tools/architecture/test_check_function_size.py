"""Tests for check_function_size.py on small made-up sources.

    python3 -I -m unittest discover -s Client/tools/architecture -p 'test_check_function_size.py' -v
"""
import contextlib
import io
import pathlib
import tempfile
import unittest

import check_function_size


def body(lines: int, indent: str = '') -> str:
    """A body of `lines` lines, braces included."""
    return f'{indent}{{\n' + ''.join(f'{indent}    Step({index});\n' for index in range(lines - 2)) + f'{indent}}}\n'


def function(name: str, lines: int) -> str:
    """A free function whose signature and body take `lines` lines."""
    return f'void {name}()\n' + body(lines - 1)


class FunctionsTest(unittest.TestCase):
    def names(self, text):
        return [(found.name, found.line, found.lines) for found in check_function_size.functions(text, 'A.cpp')]

    def test_a_function_runs_from_its_signature_to_its_closing_brace(self):
        self.assertEqual(self.names('// A comment.\nint F(int a)\n{\n    return a;\n}\n'), [('F', 2, 4)])

    def test_blocks_lambdas_and_local_classes_count_with_their_function(self):
        text = ('void F()\n{\n    if (a)\n    {\n        G();\n    }\n'
                '    const auto g = [](int b)\n    {\n        return b;\n    };\n'
                '    struct Local\n    {\n        void H()\n        {\n        }\n    };\n}\n')
        self.assertEqual(self.names(text), [('F', 1, 17)])

    def test_namespaces_types_and_control_blocks_are_not_functions(self):
        text = ('namespace Client\n{\nstruct S\n{\n    int a;\n};\nenum class E\n{\n    A,\n};\n'
                'constexpr int Table[] =\n{\n    1,\n};\n} // namespace Client\n')
        self.assertEqual(self.names(text), [])

    def test_a_member_defined_in_its_class_is_a_function(self):
        text = 'struct S\n{\n    int F() const\n    {\n        return 1;\n    }\n};\n'
        self.assertEqual(self.names(text), [('F', 3, 4)])

    def test_signatures_over_several_lines_keep_their_name(self):
        text = ('Core::Expected<std::vector<int>, std::string> Owner::Read(const Input& input,\n'
                '                                                       int count)\n{\n}\n'
                'Owner::Owner(int a)\n    : m_a(a)\n{\n}\n'
                'bool operator==(const S& a, const S& b)\n{\n    return true;\n}\n')
        self.assertEqual(self.names(text), [('Owner::Read', 1, 4), ('Owner::Owner', 5, 4), ('operator==', 9, 4)])

    def test_braces_in_comments_and_literals_are_not_read(self):
        text = 'void F()\n{\n    const char* text = "\\n}\\n";\n// }\n    G();\n}\n'
        self.assertEqual(self.names(text), [('F', 1, 6)])


class CheckFunctionSizeTest(unittest.TestCase):
    def setUp(self):
        temporary = tempfile.TemporaryDirectory()
        self.addCleanup(temporary.cleanup)
        self.dir = pathlib.Path(temporary.name)
        self.src = self.dir / 'src'
        self.src.mkdir()
        self.baseline = self.dir / 'baseline.tsv'
        self.exceptions = self.dir / 'exceptions.tsv'
        self.baseline.write_text('file\tfunction\tlines\n', encoding='utf-8')
        self.exceptions.write_text('file\tfunction\twhy\n', encoding='utf-8')

    def source(self, path, text):
        file = self.src / path
        file.parent.mkdir(parents=True, exist_ok=True)
        file.write_text(text, encoding='utf-8')

    def baseline_rows(self, *rows):
        self.baseline.write_text('file\tfunction\tlines\n' + ''.join('\t'.join(map(str, row)) + '\n' for row in rows),
                                 encoding='utf-8')

    def run_check(self, *extra):
        output = io.StringIO()
        with contextlib.redirect_stdout(output):
            code = check_function_size.main(['--src', str(self.src), '--baseline', str(self.baseline),
                                             '--exceptions', str(self.exceptions), *extra])
        return code, output.getvalue()

    def test_a_function_at_the_limit_passes(self):
        self.source('game/A.cpp', function('Short', 60))
        code, output = self.run_check()
        self.assertEqual(code, 0, output)

    def test_a_new_function_over_the_limit_fails(self):
        self.source('game/A.cpp', function('Long', 61))
        code, output = self.run_check()
        self.assertEqual(code, 1)
        self.assertIn('game/A.cpp:1 Long: 61 lines; the limit is 60', output)

    def test_a_baseline_row_allows_its_size_and_not_one_line_more(self):
        self.baseline_rows(('game/A.cpp', 'Long', 70))
        self.source('game/A.cpp', function('Long', 70))
        self.assertEqual(self.run_check()[0], 0)
        self.source('game/A.cpp', function('Long', 71))
        code, output = self.run_check()
        self.assertEqual(code, 1)
        self.assertIn('Long: 71 lines; its baseline row allows 70', output)

    def test_a_shrunk_function_fails_until_the_baseline_shrinks(self):
        self.baseline_rows(('game/A.cpp', 'Long', 70))
        self.source('game/A.cpp', function('Long', 65))
        code, output = self.run_check()
        self.assertEqual(code, 1)
        self.assertIn('game/A.cpp Long: 70 -> 65', output)
        self.assertEqual(self.run_check('--shrink-baseline')[0], 0)
        self.assertEqual(self.baseline.read_text(encoding='utf-8'), 'file\tfunction\tlines\ngame/A.cpp\tLong\t65\n')
        self.assertEqual(self.run_check()[0], 0)

    def test_a_row_whose_function_left_is_dropped_by_the_shrink(self):
        self.baseline_rows(('game/A.cpp', 'Gone', 70), ('game/A.cpp', 'Split', 80))
        self.source('game/A.cpp', function('Split', 40))
        code, output = self.run_check()
        self.assertEqual(code, 1)
        self.assertIn('game/A.cpp Gone: 70 -> gone', output)
        self.assertIn('game/A.cpp Split: 80 -> gone', output)
        self.run_check('--shrink-baseline')
        self.assertEqual(self.baseline.read_text(encoding='utf-8'), 'file\tfunction\tlines\n')

    def test_the_shrink_never_adds_or_grows_a_row(self):
        self.baseline_rows(('game/A.cpp', 'Long', 70))
        self.source('game/A.cpp', function('Long', 75) + function('New', 61))
        code, output = self.run_check('--shrink-baseline')
        self.assertEqual(code, 1)
        self.assertIn('Long: 75 lines; its baseline row allows 70', output)
        self.assertIn('New: 61 lines; the limit is 60', output)
        self.assertEqual(self.baseline.read_text(encoding='utf-8'), 'file\tfunction\tlines\ngame/A.cpp\tLong\t70\n')

    def test_functions_of_one_name_match_its_rows_from_the_largest_down(self):
        self.baseline_rows(('game/A.cpp', 'Draw', 90), ('game/A.cpp', 'Draw', 70))
        self.source('game/A.cpp', function('Draw', 70) + function('Draw', 90))
        self.assertEqual(self.run_check()[0], 0)
        self.source('game/A.cpp', function('Draw', 80) + function('Draw', 80))
        code, output = self.run_check()
        self.assertEqual(code, 1)
        self.assertIn('Draw: 80 lines; its baseline row allows 70', output)

    def test_an_exception_is_not_measured(self):
        self.exceptions.write_text('file\tfunction\twhy\ngame/A.cpp\tByType\tthe switch on the type of 0x401000\n',
                                   encoding='utf-8')
        self.source('game/A.cpp', function('ByType', 300))
        code, output = self.run_check()
        self.assertEqual(code, 0, output)
        self.assertIn('1 exceptions', output)

    def test_an_exception_that_names_no_function_fails(self):
        self.exceptions.write_text('file\tfunction\twhy\ngame/A.cpp\tGone\tthe switch of 0x401000\n',
                                   encoding='utf-8')
        self.source('game/A.cpp', function('Kept', 10))
        code, output = self.run_check()
        self.assertEqual(code, 1)
        self.assertIn('game/A.cpp Gone', output)

    def test_an_exception_needs_a_why(self):
        self.exceptions.write_text('file\tfunction\twhy\ngame/A.cpp\tByType\t \n', encoding='utf-8')
        code, output = self.run_check()
        self.assertEqual(code, 1)
        self.assertIn('needs a why', output)

    def test_a_baseline_row_at_the_limit_is_invalid(self):
        self.baseline_rows(('game/A.cpp', 'Short', 60))
        code, output = self.run_check()
        self.assertEqual(code, 1)
        self.assertIn('not over 60', output)


if __name__ == '__main__':
    unittest.main()
