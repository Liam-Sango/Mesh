"""Check package provenance in a disposable repository, even from a source ZIP."""
import os
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile
import unittest
from unittest.mock import patch
from zipfile import ZipFile

sys.path.insert(0, str(Path(__file__).resolve().parents[2] / 'tools'))
from verify_release import SOURCE, source_package


@unittest.skipUnless(shutil.which('git'), 'Release packaging requires Git')
class SnapshotTest(unittest.TestCase):
    @patch.dict(os.environ)
    def test_committed_files_only(self):
        # A parent Git hook may export its own repository and index paths.
        for name in list(os.environ):
            if name.startswith("GIT_"):
                del os.environ[name]
        os.environ["GIT_CONFIG_NOSYSTEM"] = "1"
        os.environ["GIT_CONFIG_GLOBAL"] = os.devnull
        with tempfile.TemporaryDirectory() as temp:
            root = Path(temp) / 'repo'
            work = Path(temp) / 'packages'
            root.mkdir()
            work.mkdir()

            def git(*args):
                subprocess.run(['git', *args], cwd=root, check=True)

            git('init', '-q')
            readme = root / 'README.md'
            readme.write_bytes(b'committed')
            git('add', 'README.md')
            git('-c', 'user.name=Test', '-c', 'user.email=test@example.invalid',
                'commit', '--no-gpg-sign', '-qm', 'fixture')
            (root / 'tools').mkdir()
            (root / 'tools/draft.json').write_bytes(b'private')
            with ZipFile(source_package(root, work)) as package:
                self.assertEqual(package.namelist(), [SOURCE + '/README.md'])
                self.assertEqual(package.read(package.namelist()[0]), b'committed')
            readme.write_bytes(b'uncommitted')
            with self.assertRaises(ValueError):
                source_package(root, work)
            git('add', 'README.md')
            with self.assertRaises(ValueError):
                source_package(root, work)


if __name__ == '__main__':
    unittest.main()
