import subprocess
import sys
import unittest

from watch_app.build_probe import ROOT


class DjtalkHookTests(unittest.TestCase):
    def test_actual_arm_hook_at_three_module_addresses(self):
        subprocess.run([sys.executable,str(ROOT/"scripts/patch_djtalk_text.py")],
                       cwd=ROOT,check=True,capture_output=True)
        from watch_app.djtalk_hook_host import run_suite
        self.assertEqual(run_suite(ROOT/"var/djtalk-text-patch"),36)


if __name__=="__main__":unittest.main()
