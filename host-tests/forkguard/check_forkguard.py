#!/usr/bin/env python3
"""Keep what CrossRetro removed removed, and keep the upstream author's hosts out.

Two checks, both aimed at the one moment they matter: right after a merge
from CrossPlay or CrossPoint (UPDATING.md).

1. Nothing listed in removed.txt is back in the tree (tracked, or new and
   not ignored). Upstream still edits these files; git then reports a
   modify/delete conflict, and "take theirs" quietly restores an app.
2. No firmware source, device web page or CrossRetro page names a host of the
   upstream author's (ma-r-s.com and its subdomains) inside a string. Comments
   may mention them as history; code may not call them.
"""

import pathlib
import re
import subprocess
import sys

REPO = pathlib.Path(__file__).resolve().parents[2]
HERE = pathlib.Path(__file__).resolve().parent

failures = 0
checks = 0


def check(ok, message):
    global failures, checks
    checks += 1
    if not ok:
        failures += 1
        print(f"FAIL forkguard  {message}")


def tree_files():
    out = subprocess.run(
        ["git", "ls-files", "--cached", "--others", "--exclude-standard", "-z"],
        cwd=REPO, capture_output=True, check=True,
    ).stdout.decode("utf-8", "replace")
    return [p for p in out.split("\0") if p and (REPO / p).is_file()]


files = tree_files()

removed = []
for raw in (HERE / "removed.txt").read_text(encoding="utf-8").splitlines():
    line = raw.strip()
    if line and not line.startswith("#"):
        removed.append(line)
check(len(removed) > 10, "removed.txt lost its entries")
for entry in removed:
    if entry.endswith("/"):
        back = [p for p in files if p.startswith(entry)]
    else:
        back = [p for p in files if p == entry]
    check(not back, f"{entry} is back ({len(back)} file(s), e.g. {back[0] if back else ''}); see UPDATING.md")

# Hosts in strings. A string literal on one line that names the host.
HOST = re.compile(r"""["'][^"'\n]*\bma-r-s\.com""")
SCAN_SUFFIXES = {".c", ".cpp", ".h", ".hpp", ".ino", ".html", ".inc", ".js", ".mjs", ".css", ".ini", ".yml", ".yaml"}
SCAN_ROOTS = ("src/", "lib/", "pages/", "platformio.ini", ".github/workflows/pages.yml")
scanned = 0
for p in files:
    if not p.startswith(SCAN_ROOTS) or pathlib.PurePosixPath(p).suffix not in SCAN_SUFFIXES:
        continue
    scanned += 1
    text = (REPO / p).read_text(encoding="utf-8", errors="replace")
    for number, line in enumerate(text.splitlines(), 1):
        stripped = line.lstrip()
        if stripped.startswith(("//", "*", "/*", "#", ";")):
            continue
        if HOST.search(line):
            check(False, f"{p}:{number} names an upstream host in code: {stripped[:120]}")
check(scanned > 500, f"only {scanned} files scanned; the scan roots moved")

# The device's QR codes must point at CrossRetro's own pages.
site_urls = (REPO / "src/apps_local/SiteUrls.h").read_text(encoding="utf-8")
check('"hakarune.github.io/CrossRetro"' in site_urls, "SiteUrls.h no longer points at hakarune.github.io/CrossRetro")
releases = (REPO / "src/network/ReleaseSources.h").read_text(encoding="utf-8")
check("repos/hakarune/CrossRetro/releases" in releases, "ReleaseSources.h no longer asks CrossRetro's releases")

print(f"{checks} checks, {failures} failed")
sys.exit(1 if failures else 0)
