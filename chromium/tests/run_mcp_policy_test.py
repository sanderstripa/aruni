"""Compile and run the standalone MCP policy tests."""
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

HERE = Path(__file__).resolve().parents[1]
NATIVE = HERE / "native"


def main():
    compiler = shutil.which("g++") or shutil.which("clang++")
    if not compiler:
        print("No host C++ compiler; skipped standalone policy binary.")
        return 0
    with tempfile.TemporaryDirectory() as directory:
        root = Path(directory)
        (root / "aruni_mcp_policy.h").write_text(
            (NATIVE / "aruni_mcp_policy.h").read_text(encoding="utf-8"), encoding="utf-8")
        source = (NATIVE / "aruni_mcp_policy.cc").read_text(encoding="utf-8").replace(
            '#include "chrome/browser/ui/webui_browser/aruni_mcp_policy.h"',
            '#include "aruni_mcp_policy.h"',
        )
        (root / "aruni_mcp_policy.cc").write_text(source, encoding="utf-8")
        (root / "mcp_policy_test.cc").write_text(
            (HERE / "tests" / "mcp_policy_test.cc").read_text(encoding="utf-8"), encoding="utf-8")
        binary = root / "mcp_policy_test"
        subprocess.check_call(
            [compiler, "-std=c++20", "-O0", "-Wall", "-Wextra",
             str(root / "aruni_mcp_policy.cc"), str(root / "mcp_policy_test.cc"),
             "-o", str(binary)]
        )
        subprocess.check_call([str(binary)])
    return 0


if __name__ == "__main__":
    sys.exit(main())
