# Releasing CrossRetro

How builds, versions and releases work, and what to do to publish one. GitHub
does the compiling: you push, and for a release you push a tag.

## What builds by itself

`.github/workflows/crossretro-build.yml` runs on every push to `crossretro/main`,
on every pull request into it, and on every tag that starts with `v`. Each run:

1. **Host tests.** CrossRetro's suites (`artpack`, `apple2`, `basic`, `wallfind`,
   `zmachine`, `pet`, `quest`) and the repo-wide guards (`docsclaims`,
   `nodash`, `forkguard`, `backgesture`, `chromeguard`, `brand`, `checksh`,
   `homeshelf`, `release`).
2. **The eight images**, four X4 Pro and four X4, built in parallel. Each run
   keeps them as artifacts for 14 days (the run's page on GitHub, Artifacts), so
   any commit can be flashed without building it locally.
3. **On a tag only: a GitHub release** with the images attached and notes listing
   the commits since the previous tag.

Two other workflows matter:

| Workflow | When | What |
| --- | --- | --- |
| `pages.yml` | a push that changes `pages/`, the Study files or `tools_local/pages/` | publishes [hakarune.github.io/CrossRetro](https://hakarune.github.io/CrossRetro/) |
| `crossplay-ci.yml` | nightly, and by hand | CrossPlay's full check: every board, cppcheck, clang-format 21, the simulator |

The rest (`ci.yml`, `release.yml`, `release_candidate.yml`, `crossplay-*.yml`)
are CrossPlay's and kept for clean merges; their headers say whether they run
here. **`scripts_local/ship.sh` is CrossPlay's maintainer script and publishes
to `ma-r-s/crossplay`. Never run it from this checkout.**

## The images

The X4 Pro (ESP32-S3) has four images:

| Image | Build (dev / release) | Shelf | Update file |
| --- | --- | --- | --- |
| quest | `x4pro` / `gh_release_x4pro` | Reading Quest, Game Boy | `firmware.bin` |
| pet | `x4pro_pet` / `gh_release_x4pro_pet` | PET, Game Boy | `firmware-pet.bin` |
| plain | `x4pro_plain` / `gh_release_x4pro_plain` | neither companion, Game Boy | `firmware-plain.bin` |
| both | `x4pro_both` / `gh_release_x4pro_both` | Reading Quest and PET, no Game Boy | `firmware-both.bin` |

The X4 edition (ESP32-C3, no PSRAM, no touch) has four images of its own. It
never has the Game Boy or the Apple II, and its update files are separate from
the X4 Pro's so one device is never offered the other's image:

| Image | Build (dev / release) | Shelf | Update file |
| --- | --- | --- | --- |
| quest | `x4_quest` / `gh_release_x4_quest` | Reading Quest | `firmware-x4.bin` |
| pet | `x4_pet` / `gh_release_x4_pet` | PET | `firmware-x4-pet.bin` |
| plain | `x4_plain` / `gh_release_x4_plain` | neither companion | `firmware-x4-plain.bin` |
| both | `x4_both` / `gh_release_x4_both` | Reading Quest and PET | `firmware-x4-both.bin` |

The four flags in `src/apps_local/Shelf.cpp` make the difference:
`CROSSRETRO_APP_QUEST` (default 1), `CROSSRETRO_APP_PET` (default 0),
`CROSSRETRO_APP_GAMEBOY` (default 1) and `CROSSRETRO_EDITION_X4` (default 0,
which leaves out the Game Boy and Apple II). `src/network/FirmwareBoardTag.h`
turns the same flags into the update file each image asks for, so an
over-the-air update keeps a device on the image it already runs. A new image
needs all three places: the flags, a `[env:gh_release_<name>]` in
`platformio.ini`, and a row in the workflow's matrix.

Every release also carries, per image, `crossretro-<version>-x4pro-<image>-full.bin`
for the X4 Pro and `crossretro-<version>-x4-<image>-full.bin` for the X4
(bootloader, partition table and app, written at `0x0` for a first install):
sixteen files in all. The notes show, per image, the `firmware*.bin` the
browser installer takes and the `-full.bin` esptool takes; the installer
refuses a `-full.bin` ("declared size ... does not match file size"). The
`.elf` files for reading crash dumps stay in the run's artifacts.

The X4 edition images are built since 2026-12-15 but have never been run on
hardware.

## Versions

A device compares a release's tag with the version compiled into it, and reads
**only the first three numbers** (`OtaUpdater::isUpdateNewer`, `sscanf("%d.%d.%d")`).
So:

- **The tag is the version.** The workflow writes the tag (minus the `v`) into
  `[crossretro] version` before it builds, so the two can never disagree.
- **Bump the patch for every release, alphas included:** `v1.17.1-alpha.1`, then
  `v1.17.2-alpha.2`. Two tags with the same three numbers compare equal, and
  the second is never offered.
- Keep `[crossretro] version` in `platformio.ini` equal to the next tag, so a
  desk build says what it will become. Builds that are not tags are named
  `<that version>-dev.<commit>`.
- Releases are published as ordinary releases, not pre-releases, because a
  device's update check asks GitHub for the *latest* release and GitHub leaves
  pre-releases out of that. The tag's name says it is an alpha.

## Publishing a release

1. Make sure `crossretro/main` builds: the latest run of **CrossRetro build** on
   the Actions tab is green.
2. Set `[crossretro] version` in `platformio.ini` to the new version, commit and
   push.
3. Tag that commit and push the tag:
   - **GitHub Desktop:** History, right-click the commit, Create Tag..., name it
     `v1.17.1-alpha.1`, then Push origin (Desktop pushes tags with the branch).
   - **Command line:** `git tag v1.17.1-alpha.1 && git push origin v1.17.1-alpha.1`
4. Watch **CrossRetro build** run for the tag. When it finishes, the release is
   on the Releases page with its sixteen files.

To redo a failed release: delete the release and the tag on GitHub, fix, and tag
again.

## The art release

Reading Quest's and PET's art is not in the firmware. It lives in its own
release, `art-2`, which the apps' DOWNLOAD button reads
(`src/apps_local/art/ArtDownloadActivity.h` holds the URL). Make it from a card
that holds both folders:

```bash
python tools_local/quest/pack_sd.py --crossnext ../CrossNext --out <card>
python tools_local/pet/fetch_art.py --zip CrossNext-Resources.zip --out <card>
python tools_local/art/make_release.py --card <card> --out <empty folder>
```

It writes `art.txt` and one zip per app (`quest-art.zip`, `pet-art.zip`); the
device unpacks its app's zip onto the card. Publish them with the
`gh release create` line the script prints, which marks the release as a
pre-release so it is never the "latest" release a device's update check looks
at. A new art release means a new tag (`art-3`) and the new URL in
`ArtDownloadActivity.h`.

## GitHub settings this needs, once

- **Settings > Pages > Source: GitHub Actions.**
- **Settings > Environments > github-pages > Deployment branches:** must allow
  `crossretro/main`. It allowed only the old `crossboy/main` after the rename,
  and every Pages run failed with "not allowed to deploy to github-pages due to
  environment protection rules". From a terminal:
  `gh api -X POST repos/hakarune/CrossRetro/environments/github-pages/deployment-branch-policies -f name=crossretro/main -f type=branch`
- **Settings > Actions > General > Workflow permissions:** the release job asks
  for `contents: write` itself, so the default (read) is fine.
