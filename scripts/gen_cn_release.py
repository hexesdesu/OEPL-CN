#!/usr/bin/env python3
"""Generate release metadata for the OEPL-CN YellowAP release.

The AP update page expects three release assets:
  binaries.json   - AP app binaries, URLs point at this repo's release assets
  filesystem.json - WebUI files, URLs point at raw files on the main branch
  files.json      - combined inventory used by diagnostic tooling

All three are written to firmware/ next to the published binaries.

Usage:
  python3 scripts/gen_cn_release.py [commit-sha]
"""

import hashlib
import json
import subprocess
import sys
from datetime import datetime
from pathlib import Path
from typing import Optional

ROOT = Path(__file__).resolve().parent.parent
REPO = "hexesdesu/OEPL-CN"
TAG = "cn-3.01-yellow-r1"
BRANCH = "main"

AP_BINARIES = [
    "ESP32_S3_16_8_YELLOW_AP.bin",
    "ESP32_S3_16_8_YELLOW_AP_full.bin",
    "ESP32_S3_C6_NANO_AP.bin",
    "ESP32_S3_C6_NANO_AP_full.bin",
]

RELEASE_ASSETS = AP_BINARIES + [
    "bootloader_C6.bin",
    "partition-table_C6.bin",
    "OpenEPaperLink_esp32_C6.bin",
    "OpenEPaperLink_esp32_C6uart0.bin",
    "firmware_C6.json",
    "firmware_C6_Uart0.json",
]


def md5(path: Path) -> str:
    h = hashlib.md5()
    with path.open("rb") as f:
        for chunk in iter(lambda: f.read(4096), b""):
            h.update(chunk)
    return h.hexdigest()


def file_info(path: Path, name: str, url: str, remote_path: Optional[str] = None) -> dict:
    info = {"name": name, "size": path.stat().st_size, "md5": md5(path), "url": url}
    if remote_path is not None:
        # The AP update page checks and writes files by their LittleFS path.
        info["path"] = remote_path
    return info


def binaries() -> list:
    entries = []
    for name in AP_BINARIES:
        path = ROOT / "binaries" / "YellowAP" / name
        url = f"https://github.com/{REPO}/releases/download/{TAG}/{name}"
        entries.append(file_info(path, name, url))
    return entries


def filesystem() -> list:
    data = ROOT / "ESP32_AP-Flasher" / "data"
    entries = []
    groups = [
        (data / "www", "/www/"),
        (data, "/"),
        (data / "fonts", "/fonts/"),
        (data / "tagtypes", "/tagtypes/"),
    ]
    for folder, prefix in groups:
        for path in sorted(folder.glob("*")):
            if not path.is_file():
                continue
            remote_path = prefix + path.name
            url = (
                f"https://raw.githubusercontent.com/{REPO}/{BRANCH}"
                f"/ESP32_AP-Flasher/data{remote_path}"
            )
            entries.append(file_info(path, path.name, url, remote_path))
    return entries


def main() -> None:
    if len(sys.argv) > 1:
        sha = sys.argv[1]
    else:
        sha = subprocess.check_output(
            ["git", "-C", str(ROOT), "rev-parse", "HEAD"], text=True
        ).strip()

    # Release metadata lives next to the published firmware images so there is
    # no separate releases/ tree to keep in sync.
    out = ROOT / "firmware"
    out.mkdir(parents=True, exist_ok=True)

    bin_entries = binaries()
    fs_entries = filesystem()
    inventory = {
        "releaseid": TAG,
        "sha": sha,
        "repo": REPO,
        "builddate": datetime.now().strftime("%d/%m/%Y %H:%M:%S"),
        "binaries": bin_entries,
        "files": fs_entries,
    }

    for filename, payload in [
        ("binaries.json", bin_entries),
        ("filesystem.json", fs_entries),
        ("files.json", inventory),
    ]:
        (out / filename).write_text(
            json.dumps(payload, indent=4) + "\n", encoding="utf-8"
        )
        print(f"wrote {out / filename}")

    print(f"release assets: {len(RELEASE_ASSETS)}")
    print(f"webui files: {len(fs_entries)}")


if __name__ == "__main__":
    main()
