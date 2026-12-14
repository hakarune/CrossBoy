#!/usr/bin/env python3
"""Assemble CrossRetro's GitHub Pages site into one folder.

    python3 tools_local/pages/assemble.py OUT_DIR

pages/ holds what CrossRetro wrote (the landing page, SEND A LINK, Wikipedia,
and the Study page's four text files). The Study page's large files are the
ones the inherited site/ already carries, so they are copied in here at
publish time rather than kept twice in the repository:

  site/study/   fonts, ft.js/ft.wasm, tools.zip, the sample deck
  site/pyodide/ the Python runtime the Study page runs (no CDN). Those files
                are committed Brotli-compressed for a host that adds
                Content-Encoding: br (site/vercel.json). GitHub Pages cannot,
                so they are decompressed here, with Node's zlib (Node is on
                GitHub's runners) or the `brotli` command.
  site/styles.css + its fonts, as study/site.css

Run by .github/workflows/pages.yml. Run it locally and serve OUT_DIR with
`python3 -m http.server -d OUT_DIR` to try the pages.
"""

import pathlib
import shutil
import subprocess
import sys

REPO = pathlib.Path(__file__).resolve().parents[2]
SITE = REPO / "site"

STUDY_ASSETS = [
    "DejaVuSerif.ttf",
    "DejaVuSerif-LICENSE.txt",
    "NotoSansCJK.otf",
    "NotoSansCJK-LICENSE.txt",
    "ft.js",
    "ft.wasm",
    "tools.zip",
    "demo/sat-vocabulary.apkg",
]
SITE_FONTS = [
    "jersey25.woff2",
    "instrumentserif.woff2",
    "instrumentserif-italic.woff2",
    "OFL-Jersey25.txt",
    "OFL-InstrumentSerif.txt",
]


_NODE_UNBROTLI = (
    "const z=require('zlib'),f=require('fs');"
    "f.writeFileSync(process.argv[2],z.brotliDecompressSync(f.readFileSync(process.argv[1])))"
)


def unbrotli(src: pathlib.Path, dst: pathlib.Path) -> None:
    if shutil.which("node"):
        subprocess.run(["node", "-e", _NODE_UNBROTLI, str(src), str(dst)], check=True)
    elif shutil.which("brotli"):
        subprocess.run(["brotli", "-d", "-f", "-o", str(dst), str(src)], check=True)
    else:
        raise SystemExit("assemble.py: needs node or the brotli command to unpack site/pyodide")


def main() -> int:
    if len(sys.argv) != 2:
        print(__doc__)
        return 2
    out = pathlib.Path(sys.argv[1]).resolve()
    if out.exists():
        shutil.rmtree(out)
    shutil.copytree(REPO / "pages", out)

    study = out / "study"
    for name in STUDY_ASSETS:
        target = study / name
        target.parent.mkdir(parents=True, exist_ok=True)
        shutil.copy2(SITE / "study" / name, target)

    (out / "pyodide").mkdir()
    for src in sorted((SITE / "pyodide").iterdir()):
        unbrotli(src, out / "pyodide" / src.name)

    css = (SITE / "styles.css").read_text(encoding="utf-8")
    css = css.replace('url("assets/fonts/', 'url("fonts/')
    (study / "site.css").write_text(css, encoding="utf-8")
    (study / "fonts").mkdir(exist_ok=True)
    for name in SITE_FONTS:
        shutil.copy2(SITE / "assets" / "fonts" / name, study / "fonts" / name)

    # GitHub Pages runs Jekyll unless told not to, and Jekyll drops files and
    # folders it considers private (leading underscore).
    (out / ".nojekyll").write_text("", encoding="utf-8")
    print(f"assembled {sum(1 for p in out.rglob('*') if p.is_file())} files in {out}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
