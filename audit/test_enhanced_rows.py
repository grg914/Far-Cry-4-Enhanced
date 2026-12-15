"""Check the actual Graphics selector labels, capacities, IDs and INI bindings."""
from pathlib import Path
import re
import unittest


class EnhancedRows(unittest.TestCase):
    def test_graphics_bindings(self):
        root = Path(__file__).resolve().parents[1]
        code = (root / "direct-dlaa/enhanced_menu.cpp").read_text(encoding="utf-8")
        fields = re.findall(r'\{"(\w+)", &Settings::(\w+), (\d+)\}', code)
        header = (root / 'direct-dlaa/enhanced_menu.hpp').read_text(encoding='utf-8')
        count = int(re.search(r'constexpr int kRows = (\d+);', header).group(1))
        self.assertEqual(count, 60)
        self.assertEqual(len(fields), count)
        self.assertEqual(len({key for key, _, _ in fields}), count)
        self.assertEqual(len({member for _, member, _ in fields}), count)
        arrays = dict(re.findall(r'const wchar_t\* const (k\w+)\[\]\s*=\s*\{(.*?)\};', code))
        rows = re.findall(
            r'addSelector\(kFirstIndex\s*\+\s*(\d+),.*?\b(k\w+),\s*(\d+),\s*gShown\.(\w+)\);',
            code, re.S)
        self.assertEqual(sorted(int(row[0]) for row in rows), list(range(count)))
        for index, choices, size, member in rows:
            key, saved, maximum = fields[int(index)]
            with self.subTest(key=key):
                self.assertEqual(member, saved)
                self.assertEqual(int(size), int(maximum) + 1)
                self.assertEqual(len(re.findall(r'L"(?:\\.|[^"\\])*"', arrays[choices])), int(size))
