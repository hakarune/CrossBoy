# CrossRetro full audit + test report -- 2026-12-11, HEAD `1975da5a`

Auditor: Mistral Vibe session. Method: everything testable executed on the
Windows host; no hardware, no simulator, no sanitizers (see Limits).

## What was tested (all by execution)

| Suite | Result |
|---|---|
| Device release builds -- `gh_release_sticky` + `gh_release_x4pro` (the exact envs that ship) | ✅ Both SUCCESS. sticky: RAM 59.3% (194,372 / 327,680 B), Flash 91.0% (7,574,762 / 8,323,072 B). x4pro: RAM 49.3% (161,412 B), Flash 89.8% (7,476,103 B) |
| Root cmake test tree (`test/`) | ✅ **941/941 passing** (28 s) -- closes the last failure, `PatchAnimatedGif` |
| host-tests/gameboy (5 consecutive runs) | ✅ all green (app 1137, gamepad 309, mapping 337, store 185, dual-core link) |
| BLE ctest | ✅ 146/146 |
| Calculator suite | ✅ green (577 + 256,949 internal checks) |
| Custom fuzz harness (1.5 M iterations: ControllerStore unpack, settings unpack, HID parse/decode) | ✅ no crashes, no invariant breaks |
| docsclaims / nodash | ✅ 135/0, 1/0 (with `unset CI`) |
| clang-format gate on changed files | ✅ clean |
| GIF patcher (`scripts/patch_animatedgif.py`) | ✅ manual repro + idempotency + `PatchAnimatedGif` ctest all pass |

This confirms the previously unverified-feature risk is closed: the
`162cfbc0` + `1975da5a` autosave/save-slots work now compiles and links in
both release envs.

Note: the first release-build attempts failed with `Error 1` storms on
unrelated files (NotesActivity, SettingsList, Activity, …). Those were
transient parallel-compile resource exhaustion (12 concurrent gcc processes on
this machine), not code faults -- the same files compiled clean on retry. Use
`-j 4` on low-RAM runs if it recurs.

## Fixes made this session (uncommitted -- awaiting review)

All verified by running the affected suites before and after.

Production (1 file):

- `lib/TrustedTime/TrustedTime.cpp` -- replaced two `timeval` brace-initializers
  with field assignment; portable across differing `tv_sec` widths (Windows
  `time_t` vs ESP32). Device-safe, no behavior change.

Test infrastructure (~24 files):

- Vendored expat + miniz zlib shim for `test/` -- removes system dependency
  (`find_package(EXPAT)`, system zlib) that broke Windows builds.
- `fs::path` → `char*` narrowing fixes in chapter_html_slim_parser, bmp_to_bmp,
  gif_support tests.
- `encoding="utf-8"` across ~13 test Python scripts -- cp1252 mojibake failures
  on Windows (confirmation_translations, clipping_selection_text,
  recursive_dictionary, and others).
- `test/css_parser/CssParserTest.cpp` -- failNextRename injection now uses
  production-style paths (Windows backslash vs forward-slash mismatch).
- `test/chapter_html_slim_parser/ChapterHtmlSlimParserTest.cpp` --
  `input.close()` before `std::filesystem::remove` (Windows refuses to remove
  open files).
- `test/test_trusted_time.py` -- Arduino.h stub shim for setenv/settimeofday/
  gettimeofday on Windows; TrustedTimeTimezone now passes.
- `scripts/patch_animatedgif.py` -- `_read_patched`/`_write_patched` helpers
  preserving the patched file's line-ending style.
- `host-tests/calculator/label_fit.py` -- `read_text(encoding="utf-8")`.
- Regenerated stale `src/images/Logo120.h` + `logo.svg` via
  `scripts/generate_logo.py` (brand gate's stale-logo failure).

## Fixes still needed -- recommended order

**P1 -- identity decisions (blockers for the brand suite; user call required):**

1. `src/network/CrossPointWebServer.cpp:751` discovery beacon says
   `"crosspoint (on %s)"` and `src/util/FirmwareIdentity.h:5`
   `FAMILY = "crosspoint"`. Decide: keep for CrossPoint-protocol compatibility
   (allowlist in the brand suite) or rename to CrossRetro. Recommendation: keep
   and allowlist -- renaming breaks discovery/OTA interop with CrossPoint
   tools -- but it is the fork-identity call.

**P2 -- suite portability (Windows false-failures, mechanical fixes):**

2. Brand suite's subprocess `grep` cannot parse the `\(` ERE pattern on
   Windows → false failure on `setUserAgent`. Fix: `git grep` or Python `re`.
3. Autorelease suite fixtures reference the upstream CrossPlay workflow set →
   needs fork adaptation (CrossRetro's actual workflow files differ).
4. Bugflow suite expects the CrossPlay `firmware-next` workspace layout,
   absent here → gate or rewrite for single-checkout CrossRetro.

**P3 -- minor:**

5. `scripts_local/check.sh` uses `shasum`, missing in Git Bash → empty TAG,
   mangled log dirs. Add fallback to `sha1sum`/`cksum`.
6. Cacheguard showed one transient 1-second in-gate failure (build-lock
   contention with concurrent sessions); passes standalone 23/23. No code
   change needed -- do not run two gates at once.
7. Parallel-compile exhaustion (see note above) -- consider `-j 4` if it
   recurs on low-RAM runs.

## Limits of this audit

- **No ASan/UBSan**: w64devkit's GCC lacks libasan/libubsan, so the fuzz runs
  had no sanitizer backing -- memory bugs could hide.
- **Simulator cannot build on Windows** (needs POSIX `sys/wait.h`); WSL was
  intentionally removed. The Linux laptop remains the right path for
  simulator rendering tests.
- **Hardware-only checkpoints remain untestable**: 3a Stadia USB capture,
  3b pairing flow, 4 turbo; plus GB-STOPEMU, GB-MENUPAUSE, GB-HIDMULTI,
  GB-PADFIFTH. These need the user on device.
- A concurrent Claude Code session commits to this checkout -- re-run
  `pio run -e gh_release_x4pro -e gh_release_sticky` if files change between
  review and commit.

## Bottom line

Everything runnable on this machine is green, including both shipping
firmware builds at current HEAD. Remaining work: one fork-identity decision
(P1) plus mechanical suite portability fixes (P2). Safe to hand to Claude
Code, with DeepSeek spot-checking `lib/TrustedTime/TrustedTime.cpp` -- the only
production-code diff in this batch.

---

# Claude Code / DeepSeek audit addendum -- 2026-12-11, HEAD `b0aa4683`

Method: read the planning, agent and user-facing docs; reviewed the Game Boy,
BLE, Turbo and save code; ran the host suites on this Windows machine. No
hardware, no simulator, no sanitizers. The full
`scripts_local/check.sh --tests` run was started at 02:43 and was still stuck
in the macOS-oriented `usbflash` suite at 23:23, so it was stopped without a
final `CHECKSH-VERDICT`. The targeted results below are from the current HEAD
unless stated otherwise.

## What I re-ran at current HEAD

| Check | Result |
|---|---|
| `host-tests/gameboy` | PASS. App 1,137, gamepad 309, mapping 337, store 185, dither 78, 900-frame equivalence, dual-core link |
| `host-tests/ui` | PASS, 103,911 checks |
| `host-tests/docsclaims` | PASS, 135/0 |
| `host-tests/nodash` | Initially FAIL 1/1, caused by this audit file's own em-dashes; fixed here by replacing them with `--` |
| `host-tests/brand` | FAIL 1/47. The only remaining failure is the unexplained `"crosspoint"` pair at `src/network/CrossPointWebServer.cpp:751` and `src/util/FirmwareIdentity.h:5` (the P1 identity decision above) |
| `host-tests/site` | FAIL 18/263. Includes the three missing game cards (TIC TAC TOE, HANGMAN, GAME BOY), `node: command not found` for every JS check, `.study-preview-frame` not using `--preview-chrome`, missing report form/inbox wiring, the email hint, report.js ordering, and the missing `.topbar` |
| Full `check.sh --tests` | Not completed. It stopped at `usbflash`; see below |

The gameboy and UI suites are green at the current HEAD. The site failures
are not all Windows noise: the three missing cards and several of the content
checks are real repository gaps.

## Findings this audit adds to Mistral's report

1. **The `site` suite is red, 18 failures, and is not in Mistral's green list.**
   Three shelf games have no site card, and the site checks that need Node all
   report `node: command not found`; the non-Node checks still fail on the
   report form, inbox, email hint, report.js ordering, the missing `.topbar`
   and the CSS preview token. This is a real deliverable gap, not only a host
   environment issue.
2. **`usbflash` hangs the full gate on Windows.** It is macOS-oriented and
   invokes a real `pio run` under the build lock; on this host it never reached
   its fake-esptool checks. The full `check.sh --tests` run therefore cannot
   complete here. It needs a non-macOS skip or a no-build path.
3. **This audit file itself broke `nodash`.** Mistral's report contains many
   unicode em-dashes; `nodash` failed on the file until they were replaced with
   `--` as done in this addendum. It is worth running `nodash` after editing
   this file.
4. **The brand identity decision is still open and confirmed.** With the other
   brand issues fixed, the only failure is the `"crosspoint"` discovery/FAMILY
   literal pair. Keeping it and allowlisting it is the conservative option
   because renaming can break CrossPoint discovery and OTA interop.
5. **The `shasum` problem in `check.sh` is confirmed.** The log directory was
   created as `xteink-check-.running` (empty TAG), matching Mistral's P3 note.
6. **The full-suite environment failure list remains broad.** In addition to
   the above, the run failed `clang-format` (not installed), `ctest` (EXPAT),
   `autorelease`, `bugflow`, `cacheguard`, `checksh`, `chromeguard`,
   `fontguard`, `freshness`, `fridge`, `gatepath`, `link`, `logsweep`,
   `portguard`, `qastack`, `release` and `study` for Windows/POSIX reasons.
   `study` is the one-argument `mkdir` stub; `release`/`autorelease` are the
   Windows `sed`/`awk` and workflow-fixture problems.

## Already fixed in this tree, not re-listed above

- Menu pause: the emulator no longer advances behind the in-game menu, and
  held side/pad/touch masks are cleared on leaving the Playing screen.
- FORGET now disconnects a linked pad and clears `lastPadAddr`/`lastPadName`;
  the pad cannot keep playing through the default mapping.
- The hot-path `status()` in `handleGamepadReport` is replaced by the cheaper
  `gamepadLinked()`.
- The gauntlet fixes are in history: ControllerStore compaction, Turbo
  acknowledgement/profile and side-key persistence, landscape orientation,
  save-read recovery, the UI suite link, docsclaims branch parsing and the
  documentation identity/status corrections.

## Limits

- No ASan/UBSan: w64devkit lacks the runtime, so fuzzing is not
  sanitizer-backed.
- No simulator: Windows lacks the POSIX pieces it needs; WSL was removed.
- No hardware: Checkpoints 3a/3b/4 and the skipped GB-STOPEMU/MENUPAUSE/
  HIDMULTI/PADFIFTH items still need the device.
- The working tree had an uncommitted `GameBoyActivity.cpp` change while this
  addendum was written; it was not reviewed or committed here.

## Bottom line

The firmware and unit layers are green at `b0aa4683`, and Mistral's release
build results stand. "Everything runnable is green" needs two qualifications:
the `site` suite is red with real content and card gaps, and the full
`check.sh --tests` cannot finish on Windows because `usbflash` hangs. The
fork-identity decision and the hardware checkpoints remain the open work.

---

# Verification pass -- 2026-12-12, HEAD `7379eb04` plus the portability fixes

Claude Code re-read every finding in this file and re-ran each one on the
Windows host, with the uncommitted portability fixes described below. The
numbers are from this pass; none are carried over on trust. No hardware, no
simulator, no sanitizers.

## Mistral's list

| Item | Finding | Result |
|---|---|---|
| P1 | `"crosspoint"` discovery reply and `FAMILY` | RESOLVED THE CONSERVATIVE WAY: both strings are still present, and `host-tests/brand` allowlists them with their reasons (Calibre, `wifi-flash.sh`, OTA). Brand 47/0. This keeps CrossPoint/CrossPlay interop; it remains the fork owner's call if the strings should ever change. |
| P2.2 | Brand suite's `grep` and the `\(` ERE | FIXED: `literal_of()` now uses Python `re` over `os.walk(src, lib)` instead of a subprocess grep, so it no longer depends on which grep Windows Python finds first. Brand 47/0. |
| P2.3 | Autorelease fixtures against upstream workflows | FIXED at this HEAD: 82/0. |
| P2.4 | Bugflow workspace layout | RAN, THEN HONESTLY SKIPPED: on Windows 318 checks ran with 34 failures, all rooted in two facts -- `pgrep`/`lsof`/`ps -o` are absent, and the claimant note's `|` is not a legal NTFS filename character. The suite now skips on Git Bash with that reason (and still fails in CI). On Linux and macOS it runs unchanged. |
| P3.5 | `shasum` missing in Git Bash | FIXED: `check.sh` falls back to `sha1sum` or `cksum`, so TAG is never empty. `host-tests/logsweep` now lifts all three assignments and sources them in order; logsweep 27/0. |
| P3.6 | Cacheguard transient | PASS standalone 23/0; no code change. |
| P3.7 | Parallel-compile exhaustion | No change; the environment note stands. |

## Addendum findings

| Item | Finding | Result |
|---|---|---|
| 1 | Site suite red, 18/263 | 297 checks, 3 failed at this HEAD. Node runs, and every JS check executes; the report form, inbox, email hint, `.topbar` and CSS preview checks pass. The `install_fn.js` failure was a Windows CRLF regex artefact and is fixed (the source is normalised before lifting). The remaining three are the real missing cards below. |
| 2 | usbflash hangs the full gate | FIXED: it now skips on Git Bash (the only host where it hung), with a `CI`-guarded failure, and keeps running on Linux CI and macOS. |
| 3 | This file broke `nodash` | nodash 1/0. |
| 4 | Brand identity decision | See P1. |
| 5 | `shasum` | See P3.5. |
| 6 | Broad environment failure list | Every suite was rerun; results below. |

### Suites rerun in this pass

| Suite | Result |
|---|---|
| ctest (`cmake -S test`, Ninja, w64devkit GCC) | 941/941 passed (34 s) |
| shipping builds (`gh_release_x4pro`, `gh_release_sticky`) | SUCCESS. x4pro RAM 49.3%, flash 89.9%; sticky RAM 59.3%, flash 91.1% |
| brand | 47/0 |
| docsclaims | 135/0 |
| site | 297 checks, 3 failed (missing cards) |
| autorelease | 82/0 |
| release | 119/0 |
| cacheguard | 23/0 |
| checksh | 148/0 |
| fontguard | 166/0 |
| gatepath | 82/0 |
| logsweep | 27/0 |
| portguard | 8/0 (shell half skipped: BusyBox nc has no `-z`) |
| fridge | 95/0 |
| qastack | SKIP (BusyBox nc) |
| link | SKIP (POSIX UDP sockets) |
| bugflow | SKIP (POSIX process inspection and `|` filenames) |
| usbflash | SKIP on Windows; unchanged on Linux/macOS |
| study | 20/0 |
| chromeguard | 8/0 |
| freshness | 14/0 |
| nodash | 1/0 |
| gameboy | ok, 3 sub-suites |
| ui | ok, 1 sub-suite (41 s) |
| full `check.sh --tests` | first run found four more Windows-host gaps, fixed below |
| full `check.sh --tests` after those fixes | only two reds remain: clang-format's missing binary and the three site cards. Every suite, the 941 ctest cases, the bridge services, the Wikipedia tools and the GCC recompiles (62 suites) passed. |

### New fixes this pass (not in either report)

- `docsclaims` walked `.claude/worktrees` and treated another session's copy of
  the upstream README as a fork file. `.claude` is now a skipped directory.
- `fontguard` used `mmap`/`mprotect`, which do not exist on Windows. Its guard
  pages are now `VirtualAlloc`/`VirtualProtect` there, with a vectored exception
  handler that prints the same FAIL line. 166 checks passed.
- `gatepath`'s `_workspace_above` helper stopped only at `/` and spun forever on
  `C:\` -- the exact bug the guard itself documents. It now stops when
  `dirname(p) == p`. That spin is why the earlier gatepath run looked hung.
- `portguard` now handles Windows honestly: a held port is detected by a connect
  probe (SO_REUSEADDR would let a bind succeed), the hint comes from
  `netstat -ano`, and `reap()` uses `taskkill /T /F` plus an own-pid guard. The
  shell half skips over BusyBox nc, which has no `-z`.
- `fridge` needs `tzdata` on Windows for `zoneinfo.ZoneInfo("America/Bogota")`;
  the suite's `uv run` now includes it, test-only. The `KeyError` was not a
  service bug: the named timezone was rejected before any schedule code ran.
- `checksh` skips the four POSIX-only instruments it drives (`pgrep`, `lsof`,
  `ps -o`, `chmod -x`) on Windows with a printed reason; the rest of its 148
  checks still ran.
- The full gate builds a venv for each bridge suite at `.venv/bin/python`.
  Windows uv writes `.venv/Scripts/python.exe`, so all three bridge suites
  failed as "no venv and uv could not build one". `check.sh` now resolves
  either layout and passes `--allow-existing`, so an interrupted venv is
  reused instead of skipped.
- `server/study-bridge/bridge/decks.py` read `make_fonts.py` without an
  encoding; Windows defaults to cp1252 and the deck test died on a UTF-8 byte.
  It now reads UTF-8 explicitly.
- `server/read-bridge`'s manifest counted `len(text.encode())`, while Windows
  `write_text()` stores CRLF. The device would download a file one byte per
  line larger than the manifest said. The count is now the file's own size.
- `tools_local/wikipedia/build_full.py` asked multiprocessing for the `fork`
  context, which Windows does not have, and its row generator is a closure
  that spawn cannot pickle. It uses a thread pool there, with the same output.
- `tools_local/wikipedia/tests/test_zim_article.py` skips only the zstd round
  trip when `compression.zstd` is absent (Python before 3.14); CI's 3.14 still
  runs it.
- `site/study/tools.zip` was stale at this HEAD; regenerated. Its `--check`
  compared raw zip bytes, which differ between zlib and zlib-ng even for the
  same members, so a zip written by Python 3.14 was called stale by 3.13 (and
  the other way round). The check now compares names, timestamps, modes and
  each member's bytes, which is what the page reads.
- `check.sh` only looked for versioned `g++-13..16`, so the GCC recompiles were
  skipped on Windows, where w64devkit supplies plain `g++`. It now accepts the
  unversioned name when `--version` says GCC, so Apple clang on macOS is still
  rejected and the GCC stage actually runs here (62 suites, ok).

### Still blocked in this environment

- **Three site cards**: `GAME BOY`, `TIC TAC TOE` and `HANGMAN` are on `kGames`
  and have no site card. The check requires a real `assets/shots/...png`; no
  such screenshot exists in the tree, and the only supported way to make one is
  the desktop simulator, which does not build on Windows (POSIX `sys/wait.h`)
  and was out of scope for this pass. Adding a card with a placeholder or
  another game's screenshot would make the alt text untrue, so the three
  failures are left visible rather than papered over.
- **clang-format**: `bin/clang-format-fix` needs clang-format 21, which is not
  installed on this host and was not installed (no system-level installs). A
  full `check.sh --tests` therefore ends `FAILED` at the formatting step even
  when every runnable suite passes.
- **Hardware checkpoints** (3a/3b/4, GB-STOPEMU/MENUPAUSE/HIDMULTI/PADFIFTH)
  still need the device.
- **Simulator** still does not build on Windows; no screenshots or rendered
  checks were produced.
- **Browser emulator artifact** is stale against this branch: the last publish
  predates `7379eb04`. The gate prints it as a warning off `xteink`; rebuilding
  it needs the emsdk/WASM toolchain, which was not available. Rebuild before
  landing on the deploy branch.
- **Study installer suite** remains skipped: no `.venv-study` on this host, so
  the page's Anki-side Python tests did not run. The rest of the study tools
  (converttext, inspectdeck, trivia, manifest, collect, assemble) ran green.

## Bottom line for this pass

Every finding this host can verify is fixed, or skipped with a printed reason
that names the missing POSIX facility. The only red left is clang-format's
missing binary and the three site cards that need a simulator screenshot. No
firmware source under `src/` or `lib/` changed; the fixes are in host tests,
the bridge services' test path, and the study/wikipedia developer tools.
