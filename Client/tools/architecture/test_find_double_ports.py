"""Tests for find_double_ports.py on small made-up source trees.

    python3 -I -m unittest discover -s Client/tools/architecture -p 'test_find_double_ports.py' -v
"""
import pathlib
import tempfile
import unittest

import find_double_ports
from scratch_repo import run_main

ROADMAP = 'roadmap.tsv'


class FindDoublePortsTest(unittest.TestCase):
    def setUp(self):
        temporary = tempfile.TemporaryDirectory()
        self.addCleanup(temporary.cleanup)
        self.root = pathlib.Path(temporary.name)
        self.write(ROADMAP, 'address\tname\n0x4eac00\tsub_4eac00\n0x5fccc0\tsub_5fccc0\n')

    def write(self, relative, text):
        path = self.root / relative
        path.parent.mkdir(parents=True, exist_ok=True)
        path.write_text(text, encoding='utf-8')

    def report(self):
        code, output = run_main(find_double_ports.main, '--root', str(self.root), '--src', 'src', '--roadmap',
                                str(self.root / ROADMAP))
        self.assertEqual(code, 0)
        return output

    def test_two_functions_citing_one_entry_are_listed_with_their_lines(self):
        self.write('src/A.cpp', '// 0x4eac00: walks.\nvoid Walk(int x)\n{\n    Step(x);\n}\n')
        self.write('src/B.cpp', 'namespace\n{\n// 0x4eac00 again.\nbool Elf::Walk(int x,\n               int y)\n{\n'
                                '    Step(x);\n    Step(y);\n}\n}\n')
        self.assertEqual(self.report(), '0x4eac00: 2 definitions\n'
                                        '    A.cpp:2 Walk, 1 lines\n'
                                        '    B.cpp:4 Elf::Walk, 2 lines\n'
                                        '1 addresses with more than one definition\n')

    def test_bodies_equal_but_for_comments_and_spaces_are_marked_identical(self):
        self.write('src/A.cpp', '// 0x5fccc0\nfloat Dot(float a)\n{\n    return a * a; // squared\n}\n')
        self.write('src/B.h', '// 0x5fccc0\ninline float Dot(float a)\n{\n    return a  *  a;\n}\n')
        output = self.report()
        self.assertIn('    A.cpp:2 Dot, 1 lines (identical body)\n', output)
        self.assertIn('    B.h:2 Dot, 1 lines (identical body)\n', output)

    def test_one_definition_a_range_or_an_address_out_of_the_roadmap_is_not_listed(self):
        self.write('src/A.cpp', '// 0x4eac00\nvoid Walk()\n{\n}\n'
                                '// 0x4eac00..0x4eac40: the first half.\nvoid Half()\n{\n}\n'
                                '// 0x123456\nvoid Other()\n{\n}\n'
                                '// 0x123456\nvoid OtherAgain()\n{\n}\n')
        self.assertEqual(self.report(), '0 addresses with more than one definition\n')

    def test_a_struct_or_a_function_without_the_address_first_is_not_a_definition(self):
        self.write('src/A.cpp', '// 0x4eac00\nstruct Walk\n{\n};\n'
                                '// Walks, as 0x4eac00 does.\nvoid Walk()\n{\n}\n'
                                '// 0x4eac00\nvoid Walk()\n{\n}\n')
        self.assertEqual(self.report(), '0 addresses with more than one definition\n')

    def test_a_signature_after_a_body_without_a_blank_line_starts_after_it(self):
        self.write('src/A.cpp', '// 0x4eac00\nvoid First()\n{\n}\n// 0x4eac00\nvoid Second()\n{\n    Go();\n}\n')
        self.assertEqual(self.report(), '0x4eac00: 2 definitions\n'
                                        '    A.cpp:2 First, 0 lines\n'
                                        '    A.cpp:6 Second, 1 lines\n'
                                        '1 addresses with more than one definition\n')

    def test_function_name_reads_qualified_templated_and_operator_names(self):
        self.assertEqual(find_double_ports.function_name('std::optional<int> A::B::Find(std::span<int> x)'),
                         'A::B::Find')
        self.assertEqual(find_double_ports.function_name('auto Make<T>::operator()(int x) const'),
                         'Make::operator()')
        self.assertIsNone(find_double_ports.function_name('namespace Client::Messenger'))
        self.assertIsNone(find_double_ports.function_name('constexpr int Value = 3'))


if __name__ == '__main__':
    unittest.main()
