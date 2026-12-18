# Building CrossRetro

What a machine needs to build this firmware, what the gate is, and which parts
cannot be built in Termux on Android (where a good deal of it was written).

## What CrossRetro targets

Two devices:

| Device | Chip | What it gets |
| --- | --- | --- |
| **Xteink X4 Pro** | ESP32-S3: dual-core Xtensa, 16 MB flash, 8 MB PSRAM, 480x800 touch e-ink on a UC8279 controller | everything: the Game Boy and Apple II, the gamepad, Turbo |
| **Xteink X4** (the X4 edition, since 2026-12-15) | ESP32-C3: single-core RISC-V, about 380 KB SRAM, no PSRAM, no touch | the whole shelf except the Game Boy and Apple II; built, never run on a device |

The repository inherits every other device CrossPlay and CrossPoint support
(`sticky`, `papermono`, `picco`, `eego_a4`, and upstream's own C3 target
`default`), and those still build, but none of CrossRetro's work has been near
them. Turbo refuses to arm on any panel other than UC8279 variant `0x68`, by
design.

| Env | What it is |
| --- | --- |
| `x4pro` | the X4 Pro's dev build of the Reading Quest image: `LOG_LEVEL=2`, dev serial bridge on |
| `x4pro_pet`, `x4pro_plain`, `x4pro_both` | the dev builds of the other three X4 Pro images (PET; neither companion; both, without the Game Boy) |
| `gh_release_x4pro` and `gh_release_x4pro_pet`, `_plain`, `_both` | what a release ships for the X4 Pro: `LOG_LEVEL=1`, no bridge |
| `x4_quest`, `x4_pet`, `x4_plain`, `x4_both` | the X4 edition's dev builds (`CROSSRETRO_EDITION_X4`, which leaves out the emulators) |
| `gh_release_x4_quest` and `gh_release_x4_pet`, `_plain`, `_both` | what a release ships for the X4 |
| `simulator_x4_pro` | the desktop simulator, for screenshots |

You rarely need to build a release env yourself: GitHub builds all eight images
on every push to `crossretro/main` and keeps them as the run's artifacts, and a
`v` tag publishes them. [releasing.md](releasing.md) has the details.
[x4-plan.md](x4-plan.md) is the X4 edition's design: what it leaves out and its
memory budget.

## Requirements

| | |
| --- | --- |
| PlatformIO Core | 6.x (`pip install platformio`, or the VS Code extension's copy) |
| Platform | pinned in `platformio.ini`: pioarduino `platform-espressif32` **55.03.311** |
| Python | 3.9+ for the `tools_local/` and `host-tests/` scripts; 3.14 gives the Wikipedia pack tools a built-in zstd when the `zstd` program is not installed |
| C++ toolchain | a host compiler for the host tests (clang or gcc), C++17 |
| CMake + GoogleTest | for the `lib/BlePageTurner` suite; gtest is fetched by CMake |
| `uv` | for a few Python suites (`headerrow`, `wavelength`) |
| Node | only for the website build under `site/` |

The ESP32 platform pin is not advisory. It is a URL to a specific release zip,
and PlatformIO will download roughly 1 GB of toolchain on first build.

```bash
git clone --recursive https://github.com/hakarune/CrossRetro.git
cd CrossRetro
git checkout crossretro/main
git submodule update --init --recursive   # freeink-sdk at gb/main
pio run -e x4pro
```

`--recursive` resolves only because the pinned SDK commit is pushed to
`hakarune/freeink-sdk`. If it ever fails, the submodule pin was committed
without being pushed -- see [upstreams.md](upstreams.md).

> **Check which branch you are on before you build or review anything.**
>
> CrossRetro's work is on **`crossretro/main`**. The repository is a GitHub fork of
> CrossPlay, and a fork's branch list and default branch both start as the
> parent's: `hakarune/CrossRetro` inherited `xteink` and five `app/*` branches
> from `ma-r-s/crossplay`, and its default branch WAS `xteink` until it was
> changed by hand.
>
> That matters because `xteink` is CrossPlay, about 30 commits behind this
> work: no Game Boy app, no gamepad, no Turbo. A clone that lands there looks
> like a complete, working, CI-green repository, so there is nothing to notice
> -- you would simply be reading the wrong firmware. One reviewer pointed at
> the wrong branch is a wasted review.
>
> ```bash
> git rev-parse --abbrev-ref HEAD    # expect: crossretro/main
> git log --oneline -1               # expect a CrossRetro commit, not "chore: emulator rebuilt"
> ```
>
> If GitHub offers a pull request after you push, it is proposing to send
> CrossRetro's commits to CrossPlay. Dismiss it; this fork is not a contribution
> upstream is waiting for.

## The gate

```bash
scripts_local/check.sh              # host tests AND every device build
scripts_local/check.sh --tests      # host tests only, fast
scripts_local/check.sh --committed  # verify HEAD rather than your working tree
```

**Read the verdict token, never `tail` the output:**

```bash
scripts_local/check.sh --committed 2>&1 | tee /tmp/check.log
grep -o 'CHECKSH-VERDICT: [a-z-]*' /tmp/check.log
```

| Token | Meaning |
| --- | --- |
| `green` | passed, everything ran |
| `host-green-device-skipped` | passed; nothing in the diff reaches a device |
| `withheld` | suites passed but not on the code that ships. **Not a pass.** |
| `failed` | red |
| nothing at all | the run never finished: killed, crashed, or still going. **Not a pass.** |

Before any merge, also:

```bash
scripts_local/merge_state.sh        # refuses to gate a mid-conflict tree
```

## Building and gating on Windows

This is how the tree is built today (Windows 10, Git Bash). Firmware builds
take 3 to 10 minutes; the full gate over 15.

| Need | How |
| --- | --- |
| PlatformIO | `pip install platformio`; call it as `pio.exe` from Git Bash, with `PYTHONUTF8=1 PYTHONIOENCODING=utf-8` set, or the build's Python scripts trip over non-ASCII output |
| `python3` | Windows only has `python`. Put a two-line `python3` shim (`exec python "$@"`) first on PATH; many suites call `python3` |
| A host C++ compiler | [w64devkit](https://github.com/skeeto/w64devkit) on PATH (after the system dirs) gives `c++`/`cc` for the host tests |
| `clang-format` | `pip install clang-format`; the repo wrapper is `bin/clang-format-fix` |
| `zstd` (optional) | only for building Wikipedia packs; without it, run those tools with Python 3.14, which carries zstd |
| Node | the Pages assemble step uses it to unpack the Brotli-compressed Pyodide files |

```bash
export PYTHONUTF8=1 PATH="<dir with the python3 shim>:$PATH:<w64devkit>/bin"
PYTHONUTF8=1 PYTHONIOENCODING=utf-8 pio.exe run -e x4pro
./scripts_local/check.sh --tests > gate.log 2>&1; grep CHECKSH-VERDICT gate.log
```

Known on Windows: the `installer` suite is skipped without a `.venv-study`
(the Study page's Python tests), and the `site` suite fails on game cards
missing from CrossPlay's own website, which CrossRetro does not publish. If
`python3` is Python 3.14, its zlib is zlib-ng, which compresses differently
from Linux's: the logo check compares the PNG's pixels for that reason, and
any new check on generated PNGs should too.

## The website (GitHub Pages)

CrossRetro's pages are `pages/`: SEND A LINK, Wikipedia, Study. Publishing is
`.github/workflows/pages.yml`, which runs `tools_local/pages/assemble.py` to
add the Study page's large files from `site/` and unpack the Python runtime.
Try it locally:

```bash
python3 tools_local/pages/assemble.py /tmp/pages-out
mkdir -p /tmp/serve && cp -r /tmp/pages-out /tmp/serve/CrossRetro
python3 -m http.server -d /tmp/serve 8000   # then open http://127.0.0.1:8000/CrossRetro/
```

On Windows, Python's `http.server` serves `.js` as `text/plain` and the Study
page's worker refuses it; set `.js` to `text/javascript` in the handler's
`extensions_map`. GitHub Pages itself is right.

The repository's Pages source must be set once: Settings > Pages > Source:
GitHub Actions. The `github-pages` environment must also allow deploys from
`crossretro/main` (Settings > Environments); [releasing.md](releasing.md) has
the one-line command. The workflow runs only when a push changes `pages/`, the
Study files or `tools_local/pages/`; run it by hand from the Actions tab
otherwise.

## After an upstream merge

```bash
bash host-tests/forkguard/run.sh    # nothing removed came back; no upstream host in code
```

Then the gate. [UPDATING.md](../../UPDATING.md) is the full procedure.

## Running CrossRetro's own suites directly

Useful while working on one thing, and all of these run anywhere a host
compiler does, Android included. The **CrossRetro build** on GitHub runs the
list in `.github/workflows/crossretro-build.yml` on every push, `ui` (every
screen drawn and measured) among them; a suite that is not in that list runs
only where someone runs it, so add a new app's suite there.

```bash
bash host-tests/ui/run.sh                           # every screen, drawn and measured: keep it at 0 failed
bash host-tests/bible/run.sh                        # the Bible: every versification, layout and compression
bash host-tests/gameboy/run.sh                      # cores, app logic, gamepad, mapping
bash freeink-sdk/libs/display/FreeInkDisplay/test/host/run_pro.py   # panel driver + Turbo
python3 host-tests/nodash/check_nodash.py           # typography gate
bash host-tests/docsclaims/run.sh                   # docs vs code censuses

# the page-turner radio suite, including CrossRetro's radio-ownership tests
cmake -S lib/BlePageTurner/test -B build/bt && cmake --build build/bt && ctest --test-dir build/bt
```

On Android, point the CMake build dir somewhere executable (`$TMPDIR`), never
at `/storage/emulated/0`:

```bash
cmake -S lib/BlePageTurner/test -B "$TMPDIR/bt" && cmake --build "$TMPDIR/bt" -j4 && ctest --test-dir "$TMPDIR/bt"
```

## What cannot be built in Termux on Android

A substantial part of CrossRetro was written in Termux, which **cannot build
firmware at all**: PlatformIO's ESP32 toolchains have no Android build. Do not
try to install PlatformIO there.

Three further constraints shape the tree, and all three are worked around
rather than fixed:

1. **No exec bit.** Android shared storage cannot set one, so
   `scripts_local/check.sh`'s suite loop -- which executes each
   `host-tests/*/run.sh` -- cannot run as a whole. Individual suites run fine
   via `bash host-tests/<name>/run.sh`. `git config core.fileMode false` keeps
   the mode churn out of diffs.
2. **Nothing under `/storage/emulated/0` can be executed.** Host-test binaries
   must be built out of tree, under `$HOME` or `$TMPDIR`. Every suite here
   already does this; a new one must too.
3. **No symlinks** on shared storage.

So on a desktop, the first job is to run the things Android could not:

```bash
pio run -e x4pro                 # built clean 2026-12-08; the device itself has never run it
pio run -e gh_release_x4pro
scripts_local/check.sh           # the real gate, never run whole in Termux
scripts_local/sim.sh             # the simulator
```

It compiles: the first `pio run`, on 2026-12-08, found two bugs (both fixed,
see [changes.md](changes.md)), and `x4pro` and `gh_release_x4pro` now build and
link clean. Nothing has been run on hardware.
What *is* verified is everything freestanding: the emulator cores, the app
logic, the HID parser, the controller mapping, the panel driver's register
writes, the radio-ownership rules.

[PROGRESS.md](../../PROGRESS.md) lists what is deferred to a build machine.
[CHECKPOINTS.md](../../CHECKPOINTS.md) is the hardware checklist, in flashing
order.

## Flashing

Never automated from this tree, and never done from Termux.

- First install from USB via [crosspointreader.com/install](https://crosspointreader.com/install):
  your device (X4 Pro or X4), Advanced options, Custom `.bin`, pick the image's
  app file: a release's `firmware.bin` (or `firmware-pet.bin`, `-plain`,
  `-both`; on the X4 `firmware-x4.bin`, `firmware-x4-pet.bin` and so on), or
  `.pio/build/<env>/firmware.bin` from your own build. Or write a release's
  `crossretro-<version>-x4pro-<image>-full.bin` (or `-x4-<image>-full.bin`) at
  `0x0` with esptool. Worth
  doing once over serial rather than OTA, because the partition table only
  changes on a full serial flash.
- Then OTA (Settings finds a newer release and keeps the image you run), or
  `pio run -e x4pro -t upload` over USB.
- The browser emulator at [serialx.github.io/eink-qemu](https://serialx.github.io/eink-qemu/)
  runs a `-full.bin` without a device. Its Wi-Fi goes through the browser, which
  cannot fetch GitHub release files, so the art DOWNLOAD button fails there and
  works on a device.

Work through [CHECKPOINTS.md](../../CHECKPOINTS.md) in order. Checkpoint 1 is
the baseline (the fork did not break the reader), 2 is the Game Boy app, 3a
captures a real gamepad descriptor, and 4 measures Turbo.

## Working in Zed on a desktop

```bash
pip install platformio
pio run -e x4pro -t compiledb      # writes compile_commands.json for clangd
```

`compile_commands.json` and `.zed/` are both gitignored. `.clang-format` is in
the tree root; the project is formatted with it, so let Zed use it rather than
its own defaults.

If you use an AI assistant in Zed, read
[docs/crossretro/agents.md](agents.md) first -- it has the rules that keep an
agent from quietly breaking this tree, and the list of things in it that look
like bugs and are not.
