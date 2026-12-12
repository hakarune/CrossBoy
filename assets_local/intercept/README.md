# The Intercept

*The Intercept* is a short interactive story by inkle, Copyright (c) 2016 inkle
Ltd., released under the MIT licence. The full licence is in `LICENSE.txt` and
inkle's own README in `UPSTREAM-README.md`. `TheIntercept.original.ink` is the
original ink script, kept for provenance; it is not compiled into the firmware.
Upstream: https://github.com/inkle/the-intercept

`story.json` is the 46-scene adaptation CrossNext made of it (MIT,
https://github.com/manuelx900/CrossNext, branch `xteink`), copied unchanged.
`tools_local/intercept/build_story.py` turns it into
`src/apps_local/intercept/InterceptStory.cpp`, a const table in flash
(about 10 KB of prose). `host-tests/intercept/run.sh` fails if the two drift.

Not ported: CrossNext's scene illustrations, which ship as an SD-card resource
pack (`/apps/intercept/graphics.bin`) in a format this fork does not read. The
story plays as text. CrossNext's story leaves scenes 11, 12 and 26 unreachable;
they ship as it shipped them, and the host test pins that list.
