"""Verify the Beatprint-specific payload and inventory boundary."""
import importlib.util
import os
from pathlib import Path
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[2]
spec = importlib.util.spec_from_file_location('adapter', ROOT / '.github/scripts/ci-native.py')
adapter = importlib.util.module_from_spec(spec)
spec.loader.exec_module(adapter)


class AdapterTests(unittest.TestCase):
    def test_inventory(self):
        names = adapter.test_inventory(ROOT, 'linux-x86_64', '32.2.0')
        self.assertEqual(len(set(names)), 48)
        self.assertIn('jkps-editor', names)
        self.assertIn('jkps-sc-obs', names)
        self.assertIn('jkps-appbridge', names)
        self.assertIn('jkps-appbridge-obs', names)
        self.assertIn('jkps-clock-bridge', names)
        self.assertIn('jkps-clock-evidence', names)
        self.assertIn('jkps-chart-clock-obs', names)
        with self.assertRaises(ValueError):
            adapter.test_inventory(ROOT, 'windows-x64', '32.2.0')

    def test_stage(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            installed = root / 'installed'
            binary = installed / 'jkps-overlay/bin/64bit/jkps-overlay.so'
            binary.parent.mkdir(parents=True)
            binary.write_bytes(b'module')
            data = installed / 'jkps-overlay/data'
            data.mkdir()
            for name in adapter.NOTICES:
                (data / name).write_bytes((ROOT / name).read_bytes())
            workshop = installed / 'jkps-tools/jkps-workshop'
            workshop.parent.mkdir()
            workshop.write_bytes(b'workshop')
            workshop.chmod(0o755)
            staged = adapter.stage(ROOT, installed, root / 'stage', 'linux-x86_64', '32.2.0')
            self.assertEqual(staged.read_bytes(), b'module')
            self.assertFalse((root / 'stage/jkps-tools').exists())
            (data / 'LICENSE').write_text('wrong license')
            with self.assertRaises(ValueError):
                adapter.stage(ROOT, installed, root / 'bad', 'linux-x86_64', '32.2.0')
            (data / 'LICENSE').write_bytes((ROOT / 'LICENSE').read_bytes())
            (installed / 'extra').write_text('unexpected')
            with self.assertRaises(ValueError):
                adapter.stage(ROOT, installed, root / 'extra-stage', 'linux-x86_64', '32.2.0')


if __name__ == '__main__':
    unittest.main()
