import importlib.util
import os
from pathlib import Path
import tempfile
import unittest
from unittest import mock

HERE = Path(__file__).resolve().parents[1]
spec = importlib.util.spec_from_file_location("check_builder", HERE / "check_builder.py")
module = importlib.util.module_from_spec(spec)
spec.loader.exec_module(module)


class WindowsSdkDetection(unittest.TestCase):
    def test_windowssdkdir_precedes_program_files(self):
        with tempfile.TemporaryDirectory() as directory:
            sdk = Path(directory) / "Windows Kits" / "10"
            header = sdk / "Include" / "10.0.28000.0" / "um" / "Windows.h"
            debugger = sdk / "Debuggers" / "x64" / "dbghelp.dll"
            header.parent.mkdir(parents=True)
            debugger.parent.mkdir(parents=True)
            header.write_text("sdk", encoding="utf-8")
            debugger.write_text("dbg", encoding="utf-8")
            limits = {"sdk_version": "10.0.28000.0"}
            with mock.patch.dict(os.environ, {"WINDOWSSDKDIR": str(sdk)}, clear=False):
                root, found_header, found_debugger = module.find_windows_sdk(limits)
            self.assertEqual(root, sdk)
            self.assertEqual(found_header, header)
            self.assertEqual(found_debugger, debugger)

    def test_default_report_stays_out_of_the_clone(self):
        source = (HERE / "check_builder.py").read_text(encoding="utf-8")
        self.assertIn('Path(args.work_root) / "chromium-environment.json"', source)
        self.assertNotIn("chromium-environment.json\", encoding", source)


class OverlayBuildDeps(unittest.TestCase):
    def test_tab_strip_dep_uses_types_target(self):
        source = (HERE / "prepare_source.py").read_text(encoding="utf-8")
        self.assertIn("//components/browser_apis/tab_strip/types", source)
        self.assertNotIn('"//components/browser_apis/tab_strip"', source)


if __name__ == "__main__":
    unittest.main()
