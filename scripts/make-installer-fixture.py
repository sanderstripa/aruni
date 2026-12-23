"""Create a hashed Chromium-style payload ZIP for installer CI without a browser build."""

import argparse
import hashlib
import json
from pathlib import Path
import zipfile

HERE = Path(__file__).resolve().parent
ROOT = HERE.parent


def fixture_files() -> dict[str, bytes]:
    chromium = json.loads((ROOT / "chromium/source-lock.json").read_text())["chromium"]["version"]
    return {
        "Aruni.exe": b"aruni-fixture-exe",
        f"{chromium}/chrome.dll": b"aruni-fixture-chrome-dll",
        f"{chromium}/icudtl.dat": b"aruni-fixture-icu",
        f"{chromium}/resources.pak": b"aruni-fixture-pak",
        "vpn/native-host/AruniVpnHost.exe": b"aruni-fixture-vpn-host",
        "aruni_adblock.dll": b"aruni-fixture-adblock",
        "aruni_home_speech.dll": b"aruni-fixture-speech",
        "ui/speech/ggml-tiny.bin": b"aruni-fixture-speech-model",
        "ui/aruni-icon.ico": (ROOT / "ui/aruni-icon.ico").read_bytes(),
    }


def pack(output: Path) -> None:
    version = (ROOT / "chromium/VERSION").read_text().strip()
    chromium = json.loads((ROOT / "chromium/source-lock.json").read_text())["chromium"]["version"]
    files = fixture_files()
    manifest = {"distribution": chromium, "aruniVersion": version, "files": []}
    output.parent.mkdir(parents=True, exist_ok=True)
    if output.exists():
        raise FileExistsError(output)
    with zipfile.ZipFile(output, "x", compression=zipfile.ZIP_DEFLATED) as archive:
        for name, data in sorted(files.items()):
            archive.writestr(name, data)
            manifest["files"].append({"path": name, "sha256": hashlib.sha256(data).hexdigest()})
        archive.writestr("chromium-runtime-manifest.json", json.dumps(manifest, indent=2))


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--output", required=True, type=Path)
    args = parser.parse_args()
    try:
        pack(args.output.resolve())
    except (OSError, ValueError) as error:
        parser.exit(1, f"Unable to write the installer fixture payload: {error}\n")
