"""Validate transforms against pinned upstream files without a full checkout."""
import base64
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

# Directory archives keep the Windows runner under Gitiles rate limits.
ARCHIVE_DIRS = (
    "chrome/app",
    "chrome/browser/net",
    "chrome/browser/prefs",
    "chrome/browser/profiles",
    "chrome/browser/resources/webui_browser",
    "chrome/browser/ui/startup",
    "chrome/browser/ui/tabs/tab_drag_api/desktop_tab_drag_impl",
    "chrome/browser/ui/views/permissions",
    "chrome/browser/ui/webui/history",
    "chrome/browser/ui/webui/new_tab_page",
    "chrome/browser/ui/webui_browser",
    "components/browser_apis/tab_drag/adapters",
    "components/browser_apis/tab_drag/sessions",
    "components/browser_apis/tab_drag/testing",
    "testing/variations",
    "tools/grit",
    "tools/gritsettings",
)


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
            delay = int(retry_after) if retry_after and str(retry_after).isdigit() else 2 ** attempt
            time.sleep(min(delay, 30))
        except (urllib.error.URLError, TimeoutError) as error:
            last_error = error
            if attempt == 5:
                raise
            time.sleep(2 ** attempt)
    raise last_error


def revision():
    return json.loads((HERE / "source-lock.json").read_text())["chromium"]["revision"]


def fetch_file(path):
    url = f"https://chromium.googlesource.com/chromium/src/+/{revision()}/{path}?format=TEXT"
    return base64.b64decode(download(url, 45), validate=True)


def fetch_archive(src: Path, relative: str) -> None:
    url = f"https://chromium.googlesource.com/chromium/src/+archive/{revision()}/{relative}.tar.gz"
    archive = download(url, 120)
    target = src / relative
    target.mkdir(parents=True, exist_ok=True)
    with tarfile.open(fileobj=io.BytesIO(archive), mode="r:gz") as tar:
        tar.extractall(target, filter="data")


def covered_by_archive(path: str) -> bool:
    return any(path == directory or path.startswith(directory + "/") for directory in ARCHIVE_DIRS)


def main():
    hashes = json.loads((HERE / "upstream-files.json").read_text())
    with tempfile.TemporaryDirectory() as directory:
        src = Path(directory)
        for relative in ARCHIVE_DIRS:
            fetch_archive(src, relative)
        for name, expected in hashes.items():
            path = src / name
            if covered_by_archive(name):
                data = path.read_bytes()
            else:
                data = fetch_file(name)
                path.parent.mkdir(parents=True, exist_ok=True)
                path.write_bytes(data)
            if hashlib.sha256(data).hexdigest() != expected:
                raise ValueError(f"Pinned upstream digest mismatch: {name}")
        prepare(src, check=True)
        report = prepare(src)
        report["upstream_hashes_verified"] = True
        Path("chromium-source-check.json").write_text(json.dumps(report, indent=2) + "\n")
        print(f"Prepared {len(report['files'])} files against exact upstream bytes; native compile/runtime NOT RUN.")


if __name__ == "__main__":
    main()
