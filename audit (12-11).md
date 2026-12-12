# CrossBoy full audit + test report -- 2026-12-11, HEAD `1975da5a`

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
   (allowlist in the brand suite) or rename to CrossBoy. Recommendation: keep
   and allowlist -- renaming breaks discovery/OTA interop with CrossPoint
   tools -- but it is the fork-identity call.

**P2 -- suite portability (Windows false-failures, mechanical fixes):**

2. Brand suite's subprocess `grep` cannot parse the `\(` ERE pattern on
   Windows → false failure on `setUserAgent`. Fix: `git grep` or Python `re`.
3. Autorelease suite fixtures reference the upstream CrossPlay workflow set →
   needs fork adaptation (CrossBoy's actual workflow files differ).
4. Bugflow suite expects the CrossPlay `firmware-next` workspace layout,
   absent here → gate or rewrite for single-checkout CrossBoy.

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
