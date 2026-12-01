from pathlib import Path
import subprocess
import sys
import unittest

from watch_app.build_probe import package, ROOT
from watch_app.emulate_probe import emulate


class NativeProbeTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        subprocess.run([sys.executable, str(ROOT / "watch_app/build_probe.py")],
                       cwd=ROOT, check=True, capture_output=True)
        cls.data = (ROOT / "var/probe-build/00009001.app").read_bytes()

    def test_actual_arm_binary_at_three_load_addresses(self):
        for base in (0x100000, 0x510000, 0x10000000):
            with self.subTest(base=hex(base)):
                result = emulate(self.data, base, True)
                self.assertEqual(result["calls"], ["GetShell", "CloseApplet(false)"])

    def test_missing_native_objects_do_not_call_through_null(self):
        self.assertEqual(emulate(self.data, 0x100000, True, False)["calls"], [])
        self.assertEqual(emulate(self.data, 0x100000, True, True, False)["calls"], ["GetShell"])

    def test_package_rejects_misaligned_or_empty_payload(self):
        for payload in (b"", b"\x00" * 3):
            with self.assertRaises(ValueError):
                package(payload)


if __name__ == "__main__":
    unittest.main()
