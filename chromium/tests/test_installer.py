import json
from pathlib import Path
import unittest

ROOT = Path(__file__).resolve().parents[2]


class SharedInstallerWiring(unittest.TestCase):
    def test_pin_matches_merged_aruni_core(self):
        pin = json.loads((ROOT / "installer-core.json").read_text())
        self.assertEqual(pin["repository"], "sanderstripa/connect")
        self.assertEqual(pin["commit"], "81575f6da1762a3cc3bfc975ae598f3f9ac6082e")
        self.assertEqual(pin["path"], "installer-core")

    def test_build_uses_first_class_aruni_product(self):
        script = (ROOT / "scripts/build-connect-installer.ps1").read_text(encoding="utf-8")
        self.assertIn("-Product 'aruni'", script)
        self.assertNotIn("adapters/soulu", script)
        self.assertNotIn("soulu", script)
        self.assertNotIn("prepare_installer", script)
        wrapper = (ROOT / "chromium/build-installer.ps1").read_text(encoding="utf-8")
        self.assertIn("scripts/build-connect-installer.ps1", wrapper)
        self.assertIn("scripts/write-sha256sums.ps1", wrapper)
        sync = (ROOT / "scripts/sync-aruni-installer-product.ps1").read_text(encoding="utf-8")
        self.assertIn("chromium/VERSION", sync)
        self.assertIn("chromium/source-lock.json", sync)
        self.assertIn("ui-review.cjs", sync)
        fetch = (ROOT / "scripts/fetch-installer-core.ps1").read_text(encoding="utf-8")
        self.assertIn("sync-aruni-installer-product.ps1", fetch)
        build = (ROOT / "scripts/build-connect-installer.ps1").read_text(encoding="utf-8")
        self.assertIn("sync-aruni-installer-product.ps1", build)
        self.assertNotIn("prepare_installer.py", wrapper)
        self.assertNotIn("-Product soulu", wrapper)

    def test_legacy_patch_and_native_setup_are_gone(self):
        self.assertFalse((ROOT / "chromium/prepare_installer.py").exists())
        self.assertFalse((ROOT / "installer/setup.cpp").exists())
        self.assertFalse((ROOT / "installer/typography_metrics.h").exists())
        updater = (ROOT / "chromium/service/main.go").read_text(encoding="utf-8")
        self.assertIn("--aruni-prepare-update", updater)
        self.assertIn("--aruni-apply-update", updater)


if __name__ == "__main__":
    unittest.main()
