"""Exercise the three-digit boundary without registering fictional kernels."""
from pathlib import Path
import sys
import unittest

sys.path.insert(0, str(Path(__file__).resolve().parents[2] / 'tools'))
from mesh_inventory import catalogue_entries, generated_files, validate


class InventoryTest(unittest.TestCase):
    def setUp(self):
        template = catalogue_entries()[0]
        self.entries = [dict(template, id=f'S{i:02d}', slug=f'case-{i}',
                             kernel=f'area/s{i:02d}_case.c') for i in range(1, 101)]
        self.cases = {e['id']: {'pin': 'pin.' + e['slug']} for e in self.entries}

    def test_three_digits(self):
        validate(self.entries)
        files = generated_files(self.entries, self.cases)
        self.assertEqual(len(files), 3)
        for text in files.values():
            self.assertEqual(text.count('"S10"'), 1)
            self.assertEqual(text.count('"S100"'), 1)
            self.assertLess(text.index('"S99"'), text.index('"S100"'))

    def test_bad_inventory(self):
        for change in (dict(id='S10'), dict(id='S101'), dict(slug='case-10'),
                       dict(kernel='area/s10_case.c'), dict(test='../outside_test.c'),
                       dict(variant=-1), dict(variant=65536), dict(variant=True),
                       dict(sweep=dict(scale="n", sizes=[1, 1], limits=["work"])),
                       dict(sweep=dict(scale="n", sizes=[1, 2], limits=["unknown"]))):
            with self.subTest(change=change), self.assertRaises(ValueError):
                validate(self.entries[:-1] + [dict(self.entries[-1], **change)])
        del self.cases['S100']
        with self.assertRaises(ValueError):
            generated_files(self.entries, self.cases)


if __name__ == '__main__':
    unittest.main()
