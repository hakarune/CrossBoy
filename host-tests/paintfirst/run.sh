#!/bin/sh
# The busy screen has to be ASKED FOR before the socket opens.
#
#   host-tests/paintfirst/run.sh
#
# THE DEFECT (card #306). Activity::requestUpdate() defaults to DEFERRED: it
# sets a flag ActivityManager::loop() consumes at its own tail, and that tail
# cannot be reached while a blocking call sits in the same call stack. So
#
#     requestUpdate();
#     fetchSomethingSlow();
#
# never notifies the render task AT ALL. The busy state is set, the busy screen
# exists and is correct, and the panel holds the PREVIOUS screen for the whole
# transfer. Two cold testers concluded the device had died; see the memory
# a-silent-screen-reads-as-a-crash.
#
# THE FIX is requestUpdate(true), which calls xTaskNotify immediately. The frame
# then RACES the socket rather than being guaranteed ahead of it. That is the
# deliberate trade: rendering is milliseconds and a network call is seconds, so
# it wins in practice, and if it ever loses the reader sees the message slightly
# late instead of never. The ask was "it doesn't feel like it crashed", not a
# guarantee -- and a guarantee (requestUpdateAndWait) costs a synchronous window
# in which a render can overlap the fetch, which is a worse bug than the one it
# fixes.
#
# WHERE A PROGRESS CALLBACK EXISTS, IT IS BETTER THAN ANY OF THIS. A download
# with one survives a whole transfer because HttpDownloader's abort poll
# (src/network/HttpDownloader.cpp) invokes the progress callback every 50ms --
# through the connect and the headers, not just the body -- and that callback
# both repaints and pumps input. That is why Back works mid-download. Nothing
# here changes it; the sites below are the ones with no such callback.
#
# WHY A SOURCE SCAN. Which frame is on the panel when a socket opens is an ORDER
# between statements in different functions, on classes needing Storage, WiFi, a
# GfxRenderer and a FreeRTOS render task. Nothing freestanding can hold it.
#
# WHY EVERY PATTERN IS ANCHORED. A cold critic defeated the first version of
# this suite five ways: a COMMENT containing the call satisfied a grep; a
# displayBuffer() nested in an `if` satisfied a presence check; an early
# `return` above it did too; `auto lock = RenderLock(...)` evaded a check that
# grepped the spelling; and a string literal counted as code. So: comments and
# string literals are stripped properly (block comments too), every pattern
# matches a STATEMENT at an exact indent, and reachability is checked rather
# than presence.
set -e
cd "$(dirname "$0")/../.."

checks=0
failed=0
ok()  { checks=$((checks + 1)); }
bad() { checks=$((checks + 1)); failed=$((failed + 1)); echo "FAIL paintfirst  $1"; }

need_file() {
  [ -f "$1" ] || { echo "FAIL paintfirst  $1 is missing -- every scan below would pass by finding nothing"; exit 1; }
}

# Comments AND string literals, gone. Block state is tracked across lines: a
# previous version dropped only lines STARTING with // or /*, so the interior of
# a /* ... */ block survived and commenting out the call kept every check green.
#
# CHARACTER literals are skipped too, and that is not tidiness. A `'"'` -- a
# double quote inside single quotes, which XkcdActivity::fetchOne() has in its
# JSON scraper -- opened string mode that never closed, and every line of that
# function after it came back BLANK. Three checks written against it failed with
# a message about the code, when the truth was that the scanner had stopped
# reading. A stripper that silently blanks the rest of a file is the worst kind
# of instrument: it reports on nothing and looks like it reported.
nocomment() {
  awk '
    {
      line = $0; out = ""; i = 1; n = length(line)
      while (i <= n) {
        c = substr(line, i, 1); d = substr(line, i, 2)
        if (inblock) { if (d == "*/") { inblock = 0; i += 2 } else i++ }
        else if (instr) { if (c == "\\") { i += 2 } else { if (c == "\"") instr = 0; out = out " "; i++ } }
        else if (d == "/*") { inblock = 1; i += 2 }
        else if (d == "//") break
        else if (c == "\"") { instr = 1; out = out " "; i++ }
        else if (c == "'\''") {
          i++
          while (i <= n) {
            ch = substr(line, i, 1)
            if (ch == "\\") { i += 2; continue }
            i++
            if (ch == "'\''") break
          }
          out = out " "
        }
        else { out = out c; i++ }
      }
      print out
    }'
}

# Body of the function whose signature matches $2, in file $1, comments stripped.
body() {
  awk -v sig="$2" '
    !inside && $0 ~ sig { inside = 1 }
    inside { print }
    inside && /^\}/ { exit }
  ' "$1" | nocomment
}

# A statement at exactly $1 spaces of indent. Anything in a comment, a string or
# a deeper scope fails to match -- the indent IS the assertion.
stmt() { printf '^%s%s;[[:space:]]*$' "$1" "$2"; }

ahead_re() {
  text=$(cat)
  a=$(printf '%s\n' "$text" | grep -nE -- "$1" | head -1 | cut -d: -f1)
  b=$(printf '%s\n' "$text" | grep -nE -- "$2" | head -1 | cut -d: -f1)
  [ -n "$a" ] && [ -n "$b" ] && [ "$a" -lt "$b" ]
}

has_re() { printf '%s\n' "$2" | grep -qE -- "$1"; }

# REACHABILITY, not presence: no `return` of any kind may precede the statement.
# None of these render()s has an early return, so this is strict without being
# brittle; one that grows a return has to say so by failing.
reached() {
  line=$(printf '%s\n' "$2" | grep -nE -- "$1" | head -1 | cut -d: -f1)
  [ -n "$line" ] || return 1
  [ "$(printf '%s\n' "$2" | sed -n "1,$((line - 1))p" | grep -cE '(^|[^A-Za-z_])return([; ]|$)')" -eq 0 ]
}

# Every call matching $2 must have a call matching $1 within $3 CODE lines
# before it. Blank lines do not count (nocomment blanks in place), and the guard
# must be a bare statement -- `if (kNeverTrue) guard();` guards nothing.
preceded_within() {
  awk -v guard="$1" -v danger="$2" -v span="$3" '
    /^[[:space:]]*$/ { next }
    { code++ }
    $0 ~ guard { last = code }
    $0 ~ danger { if (last == 0 || code - last > span) bad = 1 }
    END { exit bad ? 1 : 0 }
  '
}

# Is the statement matching $1 executed while a RenderLock declared in an
# ENCLOSING scope is still alive? Brace depth, not proximity: an unrelated lock
# further up satisfies "is there a lock above" while the write itself runs
# unlocked. A lock protects a SCOPE. Declaration forms only, so a log message
# mentioning RenderLock does not count.
LOCKDECL='(RenderLock[[:space:]]+[A-Za-z_]|=[[:space:]]*RenderLock[(]|new[[:space:]]+RenderLock)'
locked_at() {
  printf '%s\n' "$2" | awk -v target="$1" -v lockdecl="$LOCKDECL" '
    {
      if ($0 ~ target && lockdepth > 0 && depth >= lockdepth) found = 1
      # Character by character, not a net brace count per line: a lock whose
      # scope OPENS AND CLOSES on one line (`if (x) { RenderLock d(...); }`)
      # nets to zero and stayed "alive" for the rest of the function, so a decoy
      # further up satisfied the check while the real write ran unlocked.
      lp = 0
      if (match($0, lockdecl)) lp = RSTART
      n = length($0)
      for (i = 1; i <= n; i++) {
        if (i == lp) lockdepth = (depth > 0 ? depth : 1)
        ch = substr($0, i, 1)
        if (ch == "{") depth++
        else if (ch == "}") { depth--; if (lockdepth > 0 && depth < lockdepth) lockdepth = 0 }
      }
    }
    END { exit found ? 0 : 1 }
  '
}

I2="  "
I4="    "

# ---------------------------------------------------------------------------
# CASE 2: KOReader authentication, over TLS, reachable straight from onEnter().
# The AUTHENTICATING screen existed, was correct, and had never been seen.
# ---------------------------------------------------------------------------
KOA=src/activities/settings/KOReaderAuthActivity.cpp
need_file "$KOA"
auth=$(body "$KOA" '^void KOReaderAuthActivity::onWifiSelectionComplete[(]')

if has_re "$(stmt "$I4" 'state = AUTHENTICATING')" "$auth"; then ok
else bad "onWifiSelectionComplete() no longer sets AUTHENTICATING -- there is no busy state to paint"; fi

if printf '%s\n' "$auth" | ahead_re "$(stmt "$I2" 'requestUpdate\(true\)')" "$(stmt "$I2" 'performAuthentication\(\)')"; then ok
else bad "performAuthentication() is not preceded by an unconditional requestUpdate(true); it opens TLS on this task and the panel keeps the settings page the reader just left"; fi

sites=$(nocomment < "$KOA" | grep -cE '^ +performAuthentication\(\);' || true)
if [ "$sites" = "1" ]; then ok
else bad "performAuthentication() is called $sites times; each extra site is an unpainted handshake"; fi

if reached "$(stmt "$I2" 'renderer\.displayBuffer\(\)')" "$(body "$KOA" '^void KOReaderAuthActivity::render[(]')"; then ok
else bad "KOReaderAuthActivity::render() has no REACHABLE displayBuffer() at function-body level"; fi

# CASE 3 was Instapaper, removed with the app.

# CASE 4 was xkcd's catch-up, removed with the app.

echo "$checks checks, $failed failed"
[ "$failed" -eq 0 ]
