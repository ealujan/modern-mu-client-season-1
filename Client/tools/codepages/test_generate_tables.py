import tempfile
import unittest
from pathlib import Path

import generate_tables as gen


class GenerateTablesTest(unittest.TestCase):
    def test_every_page_round_trips_its_256_bytes_through_the_encode_table(self) -> None:
        for page in gen.PAGES:
            decode = gen.decode_table(page)
            encode = gen.encode_table(decode)
            lookup = dict(encode)
            self.assertEqual(len(encode), 256, page)
            self.assertEqual(len(lookup), 256, page)
            self.assertEqual([lookup[code_point] for code_point in decode], list(range(256)), page)

    def test_encode_table_is_sorted_by_code_point(self) -> None:
        for page in gen.PAGES:
            code_points = [code_point for code_point, _ in gen.encode_table(gen.decode_table(page))]
            self.assertEqual(code_points, sorted(code_points), page)

    def test_byte_0xc6_in_1251_is_cyrillic_zhe(self) -> None:
        self.assertEqual(gen.decode_table(1251)[0xC6], 0x0416)

    def test_undefined_byte_decodes_to_the_c1_code_point_of_the_same_value(self) -> None:
        self.assertEqual(gen.decode_table(1250)[0x81], 0x81)

    def test_five_bytes_decode_to_windows_private_use_code_points(self) -> None:
        expected = {1253: {0xAA: 0xF8F9, 0xD2: 0xF8FA, 0xFF: 0xF8FB}, 1257: {0xA1: 0xF8FC, 0xA5: 0xF8FD}}
        for page, bytes_ in expected.items():
            for byte, code_point in bytes_.items():
                with self.subTest(page=page, byte=byte):
                    self.assertEqual(gen.decode_table(page)[byte], code_point)

    def test_feminine_ordinal_is_not_in_the_1253_encode_table(self) -> None:
        self.assertNotIn(0xAA, [code_point for code_point, _ in gen.encode_table(gen.decode_table(1253))])

    def test_a_code_point_above_the_bmp_fails_loudly(self) -> None:
        with self.assertRaises(ValueError):
            gen.check_in_bmp(1250, [0x10000])

    def test_an_undefined_byte_outside_c1_without_an_override_fails_loudly(self) -> None:
        with self.assertRaises(ValueError):
            gen.undefined_byte_code_point(1250, 0xAA)

    def test_running_the_generator_again_writes_the_same_file(self) -> None:
        with tempfile.TemporaryDirectory() as tmp:
            first, second = Path(tmp) / "a.cpp", Path(tmp) / "b.cpp"
            self.assertEqual(gen.main(["--out", str(first)]), 0)
            self.assertEqual(gen.main(["--out", str(second)]), 0)
            self.assertEqual(first.read_bytes(), second.read_bytes())

    def test_checked_in_file_is_up_to_date(self) -> None:
        self.assertEqual(gen.main(["--check"]), 0)

    def test_check_fails_when_the_file_differs(self) -> None:
        with tempfile.TemporaryDirectory() as tmp:
            out = Path(tmp) / "a.cpp"
            out.write_text("// stale\n")
            self.assertEqual(gen.main(["--check", "--out", str(out)]), 1)


if __name__ == "__main__":
    unittest.main()
