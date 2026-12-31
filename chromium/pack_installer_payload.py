"""Package the Windows runtime staged by Chromium's mini_installer_archive."""

import argparse
import hashlib
import json
from pathlib import Path
import struct
import tempfile
import zipfile


HERE = Path(__file__).resolve().parent
ROOT = HERE.parent


def files_below(root: Path):
    for folder, directories, files in root.walk():
        for name in sorted(directories + files):
            path = folder / name
            if path.is_symlink() or path.is_junction():
                raise ValueError(f"Linked files are not allowed in an installer payload: {path}")
        for name in sorted(files):
            path = folder / name
            if not path.is_file():
                raise ValueError(f"Not a regular installer payload file: {path}")
            yield path.relative_to(root).as_posix(), path


def verify_x64(path: Path) -> None:
    with path.open("rb") as file:
        header = file.read(64)
        if len(header) != 64 or header[:2] != b"MZ":
            raise ValueError(f"Invalid PE file: {path}")
        file.seek(struct.unpack_from("<I", header, 60)[0])
        if file.read(6) != b"PE\0\0\x64\x86":
            raise ValueError(f"Not a Windows x64 binary: {path}")


SPEECH_MODEL_SIZE = 77691713
SPEECH_MODEL_SHA256 = "be07e048e1e599ad46341c8d2a135645097a538221678b7acdd1b1919c6e1b21"


def pack(chrome_bin: Path, vpn: Path, adblock: Path, speech: Path, output: Path) -> None:
    chromium = json.loads((HERE / "source-lock.json").read_text())["chromium"]
    version = chromium["version"]
    app_version = (HERE / "VERSION").read_text().strip()
    if chrome_bin.name != "Chrome-bin" or not chrome_bin.is_dir():
        raise ValueError("Pass the Chrome-bin output of Chromium's installer archive target")
    if not vpn.is_dir():
        raise ValueError("The prepared Aruni VPN runtime is required")
    if adblock.name != "aruni_adblock.dll" or not adblock.is_file():
        raise ValueError("Pass the Release build of the Aruni ad blocker DLL")
    if speech.name != "aruni_home_speech.dll" or not speech.is_file():
        raise ValueError("Pass the Release build of the Aruni Home speech DLL (chromium/speech)")
    speech_sources = ROOT / "ui/speech"
    model = speech_sources / "ggml-tiny.bin"
    if not model.is_file() or model.stat().st_size != SPEECH_MODEL_SIZE:
        raise ValueError("ui/speech/ggml-tiny.bin is missing; run scripts/prepare-home-speech.py")
    with model.open("rb") as file:
        if hashlib.file_digest(file, "sha256").hexdigest() != SPEECH_MODEL_SHA256:
            raise ValueError("ui/speech/ggml-tiny.bin failed integrity verification")
    payload = dict(files_below(chrome_bin))
    # Aruni branding: the installed browser executable is Aruni.exe.
    payload["Aruni.exe"] = payload.pop("chrome.exe")
    payload.update((f"vpn/native-host/{name}", path) for name, path in files_below(vpn))
    payload["ui/aruni-icon.ico"] = ROOT / "ui/aruni-icon.ico"
    payload["aruni_adblock.dll"] = adblock
    # Offline Home voice search, laid out as ui/speech.
    payload["aruni_home_speech.dll"] = speech
    payload["ui/speech/ggml-tiny.bin"] = model
    for name in ("README.md", "model.LICENSE", "whisper.LICENSE"):
        payload[f"ui/speech/{name}"] = speech_sources / name
    adblock_sources = ROOT / "adblock"
    payload["licenses/adblock/LICENSE-MPL-2.0"] = adblock_sources / "LICENSE-MPL-2.0"
    payload.update((f"licenses/adblock/{name}", path)
                   for name, path in files_below(adblock_sources / "notices"))
    vision_licenses = ROOT / "ui/third_party/vision/licenses"
    payload.update((f"licenses/vision/{name}", path)
                   for name, path in files_below(vision_licenses))
    payload["licenses/vision/THIRD-PARTY.md"] = ROOT / "ui/third_party/notices/THIRD-PARTY.md"
    required = {
        "Aruni.exe", "aruni-settings.exe", "UpdateCore.exe", f"{version}/chrome.dll", f"{version}/icudtl.dat",
        f"{version}/resources.pak", "vpn/native-host/AruniVpnHost.exe",
        "vpn/native-host/xray/xray.exe", "vpn/native-host/tsudoku/tsudoku.exe",
        "vpn/native-host/components.json", "aruni_adblock.dll",
        "aruni_home_speech.dll", "ui/speech/ggml-tiny.bin",
    }
    if missing := required - payload.keys():
        raise ValueError(f"Incomplete Aruni runtime: {', '.join(sorted(missing))}")
    if any(path.name.lower() == "libcef.dll" for path in payload.values()):
        raise ValueError("Unexpected browser engine library in the payload")
    for name in required:
        if name.endswith((".exe", ".dll")):
            verify_x64(payload[name])
    if output.exists():
        raise FileExistsError(output)
    output.parent.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory(dir=output.parent) as temp:
        staged = Path(temp) / "payload.zip"
        manifest = {"distribution": version, "aruniVersion": app_version, "files": []}
        with zipfile.ZipFile(staged, "x", compression=zipfile.ZIP_DEFLATED) as archive:
            for name, path in sorted(payload.items()):
                with path.open("rb") as file:
                    sha256 = hashlib.file_digest(file, "sha256").hexdigest()
                archive.write(path, name)
                manifest["files"].append({"path": name, "sha256": sha256})
            archive.writestr("chromium-runtime-manifest.json", json.dumps(manifest, indent=2))
        staged.rename(output)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--chrome-bin", required=True, type=Path)
    parser.add_argument("--vpn", required=True, type=Path)
    parser.add_argument("--adblock-dll", required=True, type=Path)
    parser.add_argument("--speech-dll", required=True, type=Path)
    parser.add_argument("--output", required=True, type=Path)
    args = parser.parse_args()
    try:
        pack(args.chrome_bin.resolve(), args.vpn.resolve(), args.adblock_dll.resolve(),
             args.speech_dll.resolve(), args.output.resolve())
    except (OSError, ValueError) as error:
        parser.exit(1, f"Unable to package the Chromium runtime: {error}\n")
