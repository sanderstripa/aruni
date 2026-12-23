"""Validate transforms against pinned upstream files without a full checkout."""
import base64
from concurrent.futures import ThreadPoolExecutor
import hashlib
import io
import json
from pathlib import Path
import sys
import tarfile
import tempfile
import time
import urllib.error
import urllib.request

HERE = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(HERE))
from prepare_source import prepare


def download(url, timeout):
    last_error = None
    for attempt in range(6):
        try:
            with urllib.request.urlopen(url, timeout=timeout) as response:
                return response.read()
        except urllib.error.HTTPError as error:
            last_error = error
            if error.code not in {429, 500, 502, 503, 504} or attempt == 5:
                raise
            retry_after = error.headers.get("Retry-After") if error.headers else None
            delay = int(retry_after) if retry_after and retry_after.isdigit() else 2 ** attempt
            time.sleep(min(delay, 30))
        except (urllib.error.URLError, TimeoutError) as error:
            last_error = error
            if attempt == 5:
                raise
            time.sleep(2 ** attempt)
    raise last_error


def fetch(path):
    lock = json.loads((HERE / "source-lock.json").read_text())
    revision = lock["chromium"]["revision"]
    url = f"https://chromium.googlesource.com/chromium/src/+/{revision}/{path}?format=TEXT"
    return path, base64.b64decode(download(url, 45), validate=True)


def fetch_archive(src: Path, relative: str) -> None:
    lock = json.loads((HERE / "source-lock.json").read_text())
    revision = lock["chromium"]["revision"]
    url = f"https://chromium.googlesource.com/chromium/src/+archive/{revision}/{relative}.tar.gz"
    archive = download(url, 120)
    target = src / relative
    target.mkdir(parents=True, exist_ok=True)
    with tarfile.open(fileobj=io.BytesIO(archive), mode="r:gz") as tar:
        tar.extractall(target, filter="data")


def main():
    hashes = json.loads((HERE / "upstream-files.json").read_text())
    with tempfile.TemporaryDirectory() as directory:
        src = Path(directory)
        with ThreadPoolExecutor(max_workers=3) as executor:
            for name, data in executor.map(fetch, hashes):
                if hashlib.sha256(data).hexdigest() != hashes[name]:
                    raise ValueError(f"Pinned upstream digest mismatch: {name}")
                path = src / name
                path.parent.mkdir(parents=True, exist_ok=True)
                path.write_bytes(data)
        fetch_archive(src, "tools/grit")
        fetch_archive(src, "chrome/app")
        prepare(src, check=True)
        report = prepare(src)
        report["upstream_hashes_verified"] = True
        Path("chromium-source-check.json").write_text(json.dumps(report, indent=2) + "\n")
        print(f"Prepared {len(report['files'])} files against exact upstream bytes; native compile/runtime NOT RUN.")


if __name__ == "__main__":
    main()
