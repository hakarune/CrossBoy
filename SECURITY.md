# Security

CrossRetro is firmware. It runs on a device you own, talks to the network, and
listens on a radio, so it is worth saying plainly what to do if you find a
problem and what this project can honestly promise.

## Reporting something

Open a [private security advisory](https://github.com/hakarune/CrossRetro/security/advisories/new).
That reaches me and nobody else, and it lets us talk before anything is public.

If you would rather not use GitHub, a normal issue is fine for anything that is
not exploitable. Use your judgement: a crash on a malformed EPUB is an issue, a
way to run code on someone else's device from across a room is an advisory.

This is one person's side project, not a company. I will acknowledge within a
week. I will not send you a bounty, and I will credit you in the release notes
unless you ask me not to.

## What is worth reporting

The parts of this fork that take input from outside the device:

- **PLAY NEARBY** (`src/apps_local/link/`). ESP-NOW frames from any device in
  range, parsed on the device. The protocol has no authentication and no
  encryption: anything in radio range can join a match or send a packet. That is
  a deliberate trade for "two devices on a table with nothing to type", and it
  is documented rather than defended. A packet that crashes the device or writes
  outside its buffer is a bug and I want to hear about it.
- **The apps that fetch** (`src/apps_local/rss/`, `trivia/`, `weather/`,
  `connections/`). HTTP responses parsed on a device with 8MB of PSRAM and no
  memory protection: malformed XML and JSON, web pages, oversized images
  (RSS's PICTURES), redirect loops.
- **SEND A LINK** (`src/apps_local/sendlink/`). While its screen is open the
  device advertises a Bluetooth service that accepts writes from anyone in
  range, with no pairing. It takes only an http(s) address up to 1 KB, and the
  owner sees the page it opens. A write that crashes the device is a bug.
- **The SD card**. Every app reads its own state from files that a user can
  edit. Save files, packs, decks and fonts are all parsed.

Upstream's reader, EPUB engine, sync and network stack are
[CrossPoint's](https://github.com/crosspoint-reader/crosspoint-reader). If you
can reproduce a problem on stock CrossPoint, report it there: it affects far
more people, and they are better placed to fix it.

## What this project does not promise

- **No signed firmware and no verified boot.** Anyone with USB access to the
  device can flash anything onto it, including this. That is how you installed
  it and how you put CrossPoint back.
- **No security guarantees on the link layer.** See above. Do not use PLAY
  NEARBY as though it were a private channel.
- **Reading an article contacts that article's site.** RSS fetches the page
  itself. Only if you put a reader service in `/.crosspoint/reader-service.txt`
  does a third party (for example `r.jina.ai`) learn what you open.
- **Only the `crossretro/main` branch is supported.** There is no long-term
  support branch and no backported fixes; the fix goes in the next release.

## Supported versions

The latest release. CrossRetro tracks CrossPlay and CrossPoint and carries one
branch for its own work, `crossretro/main`.
