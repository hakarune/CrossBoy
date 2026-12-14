#!/usr/bin/env bash
#
# Recreate reference/inkboy at the commit CrossRetro's Game Boy port was read
# against, so the reference does not have to be copied between machines.
#
#   tools_local/crossretro/fetch-reference.sh           # shallow, ~25 MB
#   tools_local/crossretro/fetch-reference.sh --full    # with history, ~276 MB
#
# Shallow is the default because this is a tree to READ. The history is only
# worth fetching to answer "when did Ink-boy change this and why", which is a
# rarer question than "what does its driver do here".
#
# See reference/README.md for what this directory is for and what it must never
# become (a build input, a merge source).
set -euo pipefail

REPO="$(cd "$(dirname "$(readlink -f "${BASH_SOURCE[0]}")")/../.." && pwd)"
cd "$REPO"

# The commit the port was read against. Pinning matters: Ink-boy keeps moving,
# and a note in this tree saying "Ink-boy does X" is only checkable against the
# revision it was written from.
INKBOY_URL="https://github.com/hellominecraft913-dev/Ink-boy.git"
INKBOY_PIN="1589e000ef10266fd4668fbd0031367be9d1621f"
DEST="reference/inkboy"

FULL=0
for arg in "$@"; do
  case "$arg" in
    --full) FULL=1 ;;
    -h|--help) sed -n '2,14p' "$0" | sed 's/^# \{0,1\}//'; exit 0 ;;
    *) echo "unknown argument: $arg" >&2; exit 2 ;;
  esac
done

if [ -e "$DEST" ]; then
  have="$(git -C "$DEST" rev-parse HEAD 2>/dev/null || echo none)"
  if [ "$have" = "$INKBOY_PIN" ]; then
    echo "reference/inkboy is already at the pinned commit (${INKBOY_PIN:0:8})."
    exit 0
  fi
  echo "reference/inkboy exists at $have, not the pin ${INKBOY_PIN:0:8}." >&2
  echo "Move or delete it first; this script will not overwrite a tree you may have edited." >&2
  exit 1
fi

mkdir -p reference

if [ "$FULL" -eq 1 ]; then
  git clone "$INKBOY_URL" "$DEST"
  git -C "$DEST" checkout --detach "$INKBOY_PIN"
else
  # A pinned shallow fetch: clone nothing, then fetch exactly the one commit.
  # `clone --depth 1` can only take a branch tip, which is not what we want --
  # the tip moves and the notes in this tree would stop matching it.
  git init -q "$DEST"
  git -C "$DEST" remote add origin "$INKBOY_URL"
  if ! git -C "$DEST" fetch --depth 1 origin "$INKBOY_PIN"; then
    echo >&2
    echo "Could not fetch the pinned commit directly." >&2
    echo "Some servers refuse fetch-by-sha; retry with --full, which clones the history." >&2
    rm -rf "$DEST"
    exit 1
  fi
  git -C "$DEST" checkout --detach FETCH_HEAD
fi

echo
echo "reference/inkboy ready at ${INKBOY_PIN:0:8}."
echo "Read only: not a build input, not a merge source. See reference/README.md."
