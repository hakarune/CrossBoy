#!/usr/bin/env python3
"""Turn Applesauce A2R flux captures into disk images the APPLE II app plays.

    python3 tools_local/apple2/a2r2disk.py [options] INPUT...

INPUT is an .a2r file, a .zip holding one or more of them, or a folder to
search for both. Each A2R becomes one image beside its input (or in --out):

  NAME.dsk  when every sector of all 35 tracks reads with a good checksum.
            Small, and the game can save to it.
  NAME.d13  the same for a 13-sector DOS 3.2 disk (116,480 bytes). It boots
            from the 13-sector Disk II boot ROM, which goes on the card
            beside the 16-sector one.
  NAME.nib  otherwise: one revolution of each track as raw disk bytes, so
            nonstandard formats and simple copy protection survive. The
            emulator reads it but cannot save to it.

Only 5.25" A2R files are read (1.x, 2.x and 3.x), and only whole tracks 0-34: data
on half or quarter tracks and timing-based protection do not survive the
trip, and the script says so when it sees them.
Python 3 standard library only; nothing is fetched or sent anywhere.

The A2R layout follows Applesauce's published A2R 2.x and 3.x specs. A2R 1.x
has no published spec any more; as found in real files it is A2R 2.x's STRM
records with big-endian numbers, in a DATA chunk, with the metadata in an INFO
chunk after it, and both chunk sizes big-endian too.
"""
import argparse
import os
import re
import sys
import zipfile

TRACKS = 35
SECTORS = 16
SECTOR_BYTES = 256
DSK_BYTES = TRACKS * SECTORS * SECTOR_BYTES  # 143,360
SECTORS13 = 13
D13_BYTES = TRACKS * SECTORS13 * SECTOR_BYTES  # 116,480
NIB_TRACK = 6656
NIB_BYTES = TRACKS * NIB_TRACK  # 232,960
CELL_NS = 4000.0  # one bit cell on a 5.25" Apple disk
ROTATION_NS = 200_000_000.0  # 300 rpm, when a capture gives no better figure
MAX_NAME = 60  # the app's library takes names of up to 64 characters

# Physical sector -> logical sector in a DOS-order image; the same table the
# emulator uses (DiskII::kDosOrder), so a .dsk round-trips through it.
DOS_ORDER = (0x0, 0x7, 0xE, 0x6, 0xD, 0x5, 0xC, 0x4, 0xB, 0x3, 0xA, 0x2, 0x9, 0x1, 0x8, 0xF)

WRITE62 = bytes.fromhex(
    "96979A9B9D9E9FA6A7ABACADAEAFB2B3B4B5B6B7B9BABBBCBDBEBFCBCDCECFD3"
    "D6D7D9DADBDCDDDEDFE5E6E7E9EAEBECEDEEEFF2F3F4F5F6F7F9FAFBFCFDFEFF")
assert len(WRITE62) == 64
READ62 = [0xFF] * 256
for _i, _b in enumerate(WRITE62):
    READ62[_b] = _i

# DOS 3.2's 5-and-3 encoding: the same table as DiskII::kWrite53.
WRITE53 = bytes.fromhex("ABADAEAFB5B6B7BABBBDBEBFD6D7DADBDDDEDFEAEBEDEEEFF5F6F7FAFBFDFEFF")
assert len(WRITE53) == 32
READ53 = [0xFF] * 256
for _i, _b in enumerate(WRITE53):
    READ53[_b] = _i


class A2RError(Exception):
    pass


# --- A2R parsing --------------------------------------------------------------

class Capture:
    """One flux capture of one location: transition deltas in ticks."""

    def __init__(self, location, kind, data, tick_ns, rotation_ticks, solved=False):
        self.location = location
        self.kind = kind  # 1 timing, 2 bits, 3 xtiming
        self.data = data
        self.tick_ns = tick_ns
        self.rotation_ticks = rotation_ticks  # 0 when unknown
        self.solved = solved  # SLVD: exactly one revolution, already looped


class A2R:
    def __init__(self):
        self.version = 0
        self.drive_type = 0
        self.write_protected = False
        self.captures = []
        self.meta = {}


def _u16(b, o):
    return b[o] | (b[o + 1] << 8)


def _u32be(b, o):
    return (b[o] << 24) | (b[o + 1] << 16) | (b[o + 2] << 8) | b[o + 3]


def _u32(b, o):
    return b[o] | (b[o + 1] << 8) | (b[o + 2] << 16) | (b[o + 3] << 24)


def parse_a2r(blob):
    if len(blob) < 16 or blob[4:8] != b"\xff\x0a\x0d\x0a":
        raise A2RError("not an A2R file (bad header)")
    magic = blob[0:4]
    if magic == b"A2R1":
        return _parse_a2r1(blob)
    if magic == b"A2R2":
        version = 2
    elif magic == b"A2R3":
        version = 3
    else:
        raise A2RError(f"unknown A2R version {magic!r}")
    a2r = A2R()
    a2r.version = version
    pos = 8
    while pos + 8 <= len(blob):
        cid = blob[pos:pos + 4]
        size = _u32(blob, pos + 4)
        body = blob[pos + 8:pos + 8 + size]
        if len(body) < size:
            raise A2RError(f"chunk {cid!r} runs past the end of the file")
        pos += 8 + size
        if cid == b"INFO":
            if len(body) < 36:
                raise A2RError("INFO chunk too short")
            a2r.drive_type = body[33]
            a2r.write_protected = body[34] == 1
        elif cid == b"STRM" and version == 2:
            _parse_strm(body, a2r)
        elif cid == b"RWCP" and version == 3:
            _parse_rwcp(body, a2r)
        elif cid == b"SLVD" and version == 3:
            _parse_slvd(body, a2r)
        elif cid == b"META":
            for line in body.decode("utf-8", "replace").splitlines():
                if "\t" in line:
                    k, v = line.split("\t", 1)
                    a2r.meta[k.strip()] = v.strip()
    _check_drive(a2r)
    return a2r


def _check_drive(a2r):
    if a2r.drive_type in (2, 5):
        raise A2RError("a 3.5-inch disk; the APPLE II app plays 5.25-inch disks only")
    if a2r.drive_type != 1:
        raise A2RError(f"not a 5.25-inch single-sided capture (drive type {a2r.drive_type})")


def _parse_a2r1(blob):
    """A2R 1.x: eight bytes after the header, then big-endian chunks."""
    a2r = A2R()
    a2r.version = 1
    a2r.drive_type = 1  # 1.x predates 3.5-inch support
    pos = 16
    while pos + 8 <= len(blob):
        cid = blob[pos:pos + 4]
        size = _u32be(blob, pos + 4)
        body = blob[pos + 8:pos + 8 + size]
        if len(body) < size:
            raise A2RError(f"chunk {cid!r} runs past the end of the file")
        pos += 8 + size
        if cid == b"DATA":
            o = 0
            while o < len(body) and body[o] != 0xFF:
                if o + 10 > len(body):
                    raise A2RError("DATA capture header cut short")
                loc, kind = body[o], body[o + 1]
                length, loop = _u32be(body, o + 2), _u32be(body, o + 6)
                a2r.captures.append(Capture(loc, kind, body[o + 10:o + 10 + length], 125.0, loop))
                o += 10 + length
        elif cid in (b"INFO", b"META"):
            for line in body.decode("utf-8", "replace").splitlines():
                if "\t" in line:
                    k, v = line.split("\t", 1)
                    a2r.meta[k.strip()] = v.strip()
    if not a2r.captures:
        raise A2RError("A2R 1.x file with no captures")
    return a2r


def _parse_strm(b, a2r):
    o = 0
    while o < len(b):
        loc = b[o]
        if loc == 0xFF:
            break
        if o + 10 > len(b):
            raise A2RError("STRM capture header cut short")
        kind = b[o + 1]
        length = _u32(b, o + 2)
        loop = _u32(b, o + 6)
        data = b[o + 10:o + 10 + length]
        o += 10 + length
        a2r.captures.append(Capture(loc, kind, data, 125.0, loop))


def _parse_rwcp(b, a2r):
    if len(b) < 16:
        raise A2RError("RWCP chunk too short")
    tick_ns = _u32(b, 1) / 1000.0
    hard = 0
    o = 16
    while o < len(b):
        mark = b[o]
        if mark == 0x58:
            break
        if mark != 0x43:
            raise A2RError(f"RWCP capture mark {mark:#x} is not 'C'")
        kind = b[o + 1]
        loc = _u16(b, o + 2)
        n = b[o + 4]
        idx = [_u32(b, o + 5 + 4 * i) for i in range(n)]
        o += 5 + 4 * n
        length = _u32(b, o)
        data = b[o + 4:o + 4 + length]
        o += 4 + length
        rot = idx[hard] if len(idx) > hard else 0
        a2r.captures.append(Capture(loc, kind, data, tick_ns, rot))


def _parse_slvd(b, a2r):
    if len(b) < 16:
        return
    tick_ns = _u32(b, 1) / 1000.0
    o = 16
    while o < len(b):
        mark = b[o]
        if mark == 0x58:
            break
        if mark != 0x54:
            return  # not understood: fall back to the raw captures
        loc = _u16(b, o + 1)
        n = b[o + 11]
        o += 12 + 4 * n
        length = _u32(b, o)
        data = b[o + 4:o + 4 + length]
        o += 4 + length
        a2r.captures.append(Capture(loc, 1, data, tick_ns, 0, solved=True))


# --- flux -> bits -> disk bytes ----------------------------------------------

def flux_deltas(data):
    """Unpack the 255-continuation encoding into tick counts."""
    out = []
    acc = 0
    for v in data:
        acc += v
        if v != 255:
            out.append(acc)
            acc = 0
    return out


def bits_from_flux(deltas, tick_ns):
    """Bit cells from transition spacing, with a slow clock that follows the
    drive's speed. Returns (bits bytearray, end time of each bit in ticks)."""
    nominal = CELL_NS / tick_ns
    cell = nominal
    lo, hi = nominal * 0.88, nominal * 1.12
    bits = bytearray()
    times = []
    t = 0
    acc = 0
    for d in deltas:
        t += d
        acc += d
        if acc < cell * 0.5:
            continue  # a glitch shorter than half a cell joins the next one
        n = int(acc / cell + 0.5)
        if n <= 3:
            cell += (acc / n - cell) * 0.05
            cell = lo if cell < lo else hi if cell > hi else cell
        if n > 40:
            n = 40  # an unformatted stretch: the zeros carry nothing
        bits.extend(b"\x00" * (n - 1))
        bits.append(1)
        times.extend([t] * n)
        acc = 0
    return bits, times


def bits_from_bitstream(data):
    bits = bytearray()
    for byte in data:
        for k in range(7, -1, -1):
            bits.append((byte >> k) & 1)
    return bits, list(range(len(bits)))


def nibbles_from_bits(bits, times):
    """The Disk II's latch: shift bits in, and a byte is done when its top bit
    is set. Leading zeros (self-sync padding) fall out by themselves."""
    nibs = bytearray()
    ntimes = []
    reg = 0
    for i, b in enumerate(bits):
        reg = ((reg << 1) | b) & 0xFF
        if reg & 0x80:
            nibs.append(reg)
            ntimes.append(times[i])
            reg = 0
    return bytes(nibs), ntimes


def capture_nibbles(cap):
    if cap.kind == 2:
        bits, times = bits_from_bitstream(cap.data)
    else:
        bits, times = bits_from_flux(flux_deltas(cap.data), cap.tick_ns)
    return nibbles_from_bits(bits, times)


# --- sectors -----------------------------------------------------------------

def decode62(field):
    buf = [0] * 342
    prev = 0
    for k in range(342):
        v = READ62[field[k]]
        if v == 0xFF:
            return None
        prev ^= v
        buf[k] = prev
    if READ62[field[342]] != prev:
        return None
    out = bytearray(256)
    for i in range(256):
        aux = (buf[i % 86] >> ((i // 86) * 2)) & 3
        low = ((aux & 1) << 1) | ((aux & 2) >> 1)
        out[i] = ((buf[86 + i] << 2) | low) & 0xFF
    return bytes(out)


def decode53(field):
    """411 disk bytes of a DOS 3.2 data field -> 256 bytes, or None. The
    inverse of DiskII::encode53: 154 "three" values (stored last first), then
    256 "five" values; bytes come in chunks of five, the last chunk first."""
    vals = [0] * 410
    prev = 0
    for k in range(410):
        v = READ53[field[k]]
        if v == 0xFF:
            return None
        prev ^= v
        vals[k] = prev
    if READ53[field[410]] != prev:
        return None
    three = vals[153::-1]
    five = vals[154:]
    out = bytearray(256)
    for c in range(51):
        i = 50 - c
        t1, t2, t3 = three[i], three[51 + i], three[102 + i]
        out[c * 5 + 0] = (five[i] << 3 | t1 >> 2) & 0xFF
        out[c * 5 + 1] = (five[51 + i] << 3 | t2 >> 2) & 0xFF
        out[c * 5 + 2] = (five[102 + i] << 3 | t3 >> 2) & 0xFF
        out[c * 5 + 3] = (five[153 + i] << 3 | (t1 & 2) << 1 | (t2 & 2) | (t3 & 2) >> 1) & 0xFF
        out[c * 5 + 4] = (five[204 + i] << 3 | (t1 & 1) << 2 | (t2 & 1) << 1 | (t3 & 1)) & 0xFF
    out[255] = (five[255] << 3 | three[153] & 7) & 0xFF
    return bytes(out)


def _get44(n, i):
    return ((n[i] << 1) | 1) & n[i + 1]


def find_sectors(nibs, track, thirteen=False):
    """Every sector on `track` whose address and data checksums are good:
    {physical sector: 256 bytes}. 16-sector (D5 AA 96, 6-and-2) by default;
    with `thirteen`, DOS 3.2's 13-sector format (D5 AA B5, 5-and-3)."""
    mark, count, size, decode = (b"\xd5\xaa\xb5", SECTORS13, 411, decode53) if thirteen else \
        (b"\xd5\xaa\x96", SECTORS, 343, decode62)
    found = {}
    i = nibs.find(mark)
    while i >= 0 and i + 11 <= len(nibs):
        vol, trk, sec, chk = (_get44(nibs, i + 3 + 2 * k) for k in range(4))
        if (vol ^ trk ^ sec) == chk and trk == track and sec < count and sec not in found:
            j = nibs.find(b"\xd5\xaa\xad", i + 11, i + 11 + 96)
            if j >= 0 and j + 3 + size <= len(nibs):
                data = decode(nibs[j + 3:j + 3 + size])
                if data is not None:
                    found[sec] = data
        i = nibs.find(mark, i + 3)
    return found


def one_revolution(nibs, ntimes, cap):
    """NIB_TRACK bytes holding one turn of the disk, cut inside the longest run
    of sync bytes so no sector is split at the seam."""
    if not nibs:
        return b"\xff" * NIB_TRACK
    if cap.solved:
        turn = nibs
        s = _mid_longest_ff(turn, len(turn))
        turn = turn[s:] + turn[:s]
    else:
        rot = cap.rotation_ticks if cap.rotation_ticks > 0 else ROTATION_NS / cap.tick_ns
        last = ntimes[-1]
        limit = len(nibs)
        while limit > 0 and ntimes[limit - 1] > last - rot:
            limit -= 1
        if limit == 0:
            turn = nibs  # less than one turn captured: take what there is
        else:
            s = _mid_longest_ff(nibs, limit)
            e = s
            while e < len(nibs) and ntimes[e] < ntimes[s] + rot:
                e += 1
            turn = nibs[s:e]
    if len(turn) > NIB_TRACK:
        turn = _shrink_sync(turn, len(turn) - NIB_TRACK)
    return turn[:NIB_TRACK] + b"\xff" * (NIB_TRACK - len(turn[:NIB_TRACK]))


def _mid_longest_ff(nibs, limit):
    best, best_len, run_start, run = 0, 0, 0, 0
    for i in range(limit):
        if nibs[i] == 0xFF:
            if run == 0:
                run_start = i
            run += 1
            if run > best_len:
                best, best_len = run_start, run
        else:
            run = 0
    return best + best_len // 2


def _shrink_sync(turn, excess):
    """Drop sync bytes from the ends (the seam sits in a sync run) until the
    turn fits a .nib track."""
    t = bytearray(turn)
    while excess > 0 and len(t) > 1 and t[-1] == 0xFF:
        t.pop()
        excess -= 1
    while excess > 0 and len(t) > 1 and t[0] == 0xFF:
        t.pop(0)
        excess -= 1
    return bytes(t)


# --- one disk ------------------------------------------------------------------

class Result:
    def __init__(self):
        self.image = b""
        self.kind = ""
        self.sectors = SECTORS  # 13 for a DOS 3.2 disk
        self.missing = {}  # track -> number of sectors not read
        self.notes = []


def convert(a2r, want=None):
    by_track = {}
    off_track = set()
    for cap in a2r.captures:
        if cap.location % 4 == 0 and cap.location // 4 < TRACKS:
            by_track.setdefault(cap.location // 4, []).append(cap)
        elif cap.kind != 2:
            off_track.add(cap.location)
    res = Result()
    dsk = bytearray(DSK_BYTES)
    d13 = bytearray(D13_BYTES)
    nib = bytearray()
    missing13 = {}
    read16 = read13 = 0
    for t in range(TRACKS):
        caps = by_track.get(t, [])
        caps.sort(key=lambda c: (not c.solved, c.kind == 2))
        merged, merged13 = {}, {}
        best_turn, best_count = None, -1
        for cap in caps:
            nibs, ntimes = capture_nibbles(cap)
            sectors = find_sectors(nibs, t)
            sectors13 = find_sectors(nibs, t, thirteen=True) if b"\xd5\xaa\xb5" in nibs else {}
            for s, d in sectors.items():
                merged.setdefault(s, d)
            for s, d in sectors13.items():
                merged13.setdefault(s, d)
            count = max(len(sectors), len(sectors13))
            if count > best_count:
                best_turn, best_count = one_revolution(nibs, ntimes, cap), count
        for s, d in merged.items():
            o = (t * SECTORS + DOS_ORDER[s]) * SECTOR_BYTES
            dsk[o:o + SECTOR_BYTES] = d
        # A .d13 keeps sectors in address-field order, as the emulator does.
        for s, d in merged13.items():
            o = (t * SECTORS13 + s) * SECTOR_BYTES
            d13[o:o + SECTOR_BYTES] = d
        if len(merged) < SECTORS:
            res.missing[t] = SECTORS - len(merged)
        if len(merged13) < SECTORS13:
            missing13[t] = SECTORS13 - len(merged13)
        read16 += len(merged)
        read13 += len(merged13)
        nib += best_turn if best_turn is not None else b"\xff" * NIB_TRACK
    thirteen = read13 > read16
    if thirteen:
        res.sectors = SECTORS13
        res.missing = missing13
        dsk = d13
        res.notes.append("a 13-sector DOS 3.2 disk: it boots from the 13-sector Disk II boot ROM")
    # Applesauce captures every quarter track and out to track 39 as a matter
    # of course; that is only worth a word when something did not read, or
    # when the tracks past 34 really hold sectors.
    if off_track and res.missing:
        res.notes.append("the disk has half/quarter-track captures, which this conversion leaves out")
    past = 0
    for cap in a2r.captures:
        t = cap.location // 4
        if cap.location % 4 == 0 and t >= TRACKS and cap.data:
            past += bool(find_sectors(capture_nibbles(cap)[0], t, thirteen))
    if past:
        res.notes.append("sectors past track 34 were left out (the app's drive has 35 tracks)")
    res.notes += machine_notes(a2r.meta)
    kind = want or ("dsk" if not res.missing else "nib")
    if kind == "dsk" and thirteen:
        kind = "d13"
    res.kind = kind
    res.image = bytes(dsk) if kind != "nib" else bytes(nib)
    assert len(res.image) == {"dsk": DSK_BYTES, "d13": D13_BYTES, "nib": NIB_BYTES}[kind]
    return res


def machine_notes(meta):
    """The app is an Apple II+ with 64KB. The A2R metadata says what a disk
    needs (requires_machine like "2|2+|2e", requires_ram like "48K")."""
    notes = []
    machines = [m.strip().lower() for m in meta.get("requires_machine", "").split("|") if m.strip()]
    if machines and not any(m in ("2", "2+") for m in machines):
        notes.append(f"needs an Apple {', '.join(machines).upper().replace('2', 'II')}; the app is an Apple II+, so it may not run")
    ram = [r.strip().upper() for r in meta.get("requires_ram", "").split("|") if r.strip()]
    sizes = [int(r[:-1]) for r in ram if r.endswith("K") and r[:-1].isdigit()]
    if sizes and min(sizes) > 64:
        notes.append(f"needs {min(sizes)}KB of memory; the app has 64KB")
    return notes


# --- files ---------------------------------------------------------------------

def safe_stem(name):
    stem = os.path.splitext(os.path.basename(name.replace("\\", "/")))[0]
    stem = re.sub(r'[\\/:*?"<>|\x00-\x1f]', "_", stem).strip(" .")
    stem = stem.lstrip(".") or "disk"
    limit = MAX_NAME - 4
    if len(stem) > limit:
        stem = re.sub(r"\s*\(Unknown\)", "", stem)
    if len(stem) > limit:
        # Keep the end, where "(Disk 2) (Side B)" tells one disk from the next.
        m = re.search(r"(\s*\([^()]*\))+$", stem)
        tail = m.group(0).strip() if m else ""
        groups = re.findall(r"\([^()]*\)", tail)
        while len(groups) > 1 and len(" ".join(groups)) > limit // 2:
            groups.pop(0)  # drop "(USA)" before "(Disk 2) (Side B)"
        tail = " ".join(groups)[-(limit // 2):]
        head = stem[:len(stem) - len(m.group(0))] if m else stem
        room = limit - len(tail) - 1
        if len(head) > room:
            # Cut from the middle: the end of a title ("Disk 3, Side B") can
            # matter as much as its start.
            end = min(16, room // 3)
            head = head[:room - end - 1].rstrip(" .,-") + "~" + head[-end:].lstrip(" -,.")
        stem = f"{head} {tail}".strip() if tail else head
    return stem[:limit].rstrip(" .")


def unique_stem(stem, taken):
    """A different name for each disk in one run, case-blind like FAT."""
    name, n = stem, 2
    while name.lower() in taken:
        suffix = f" ({n})"
        name = stem[:MAX_NAME - 4 - len(suffix)].rstrip(" .") + suffix
        n += 1
    taken.add(name.lower())
    return name


def sources(paths):
    """(label, stem, output folder, bytes) for every A2R found under the inputs."""
    for p in paths:
        if os.path.isdir(p):
            for root, _dirs, files in os.walk(p):
                for f in sorted(files):
                    if f.lower().endswith((".a2r", ".zip")):
                        yield from sources([os.path.join(root, f)])
        elif p.lower().endswith(".zip"):
            with zipfile.ZipFile(p) as z:
                members = [m for m in z.namelist() if m.lower().endswith(".a2r") and not m.startswith("__MACOSX")]
                if not members:
                    kinds = sorted({os.path.splitext(m)[1].lower() or m for m in z.namelist()})
                    print(f"skip {p}: no .a2r inside ({', '.join(kinds)})")
                for m in members:
                    yield f"{p}:{m}", safe_stem(m), os.path.dirname(os.path.abspath(p)), z.read(m)
        elif p.lower().endswith(".a2r"):
            with open(p, "rb") as f:
                yield p, safe_stem(p), os.path.dirname(os.path.abspath(p)), f.read()
        else:
            print(f"skip {p}: not an .a2r, .zip or folder")


def main(argv=None):
    ap = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    ap.add_argument("inputs", nargs="+", help=".a2r files, .zip files holding them, or folders")
    ap.add_argument("--out", help="folder for the images (default: beside each input)")
    ap.add_argument("--nib", action="store_true", help="always write .nib")
    ap.add_argument("--dsk", action="store_true",
                    help="always write .dsk (.d13 for a 13-sector disk), with unread sectors left as zeros")
    ap.add_argument("--force", action="store_true", help="overwrite images that already exist")
    args = ap.parse_args(argv)
    want = "nib" if args.nib else "dsk" if args.dsk else None
    made = failed = 0
    taken = set()
    for label, stem, folder, blob in sources(args.inputs):
        try:
            a2r = parse_a2r(blob)
            res = convert(a2r, want)
        except (A2RError, IndexError) as e:
            print(f"FAIL {label}: {e}")
            failed += 1
            continue
        out_dir = args.out or folder
        os.makedirs(out_dir, exist_ok=True)
        stem = unique_stem(stem, taken)
        path = os.path.join(out_dir, f"{stem}.{res.kind}")
        if os.path.exists(path) and not args.force:
            print(f"skip {label}: {path} exists (--force to replace)")
            continue
        with open(path, "wb") as f:
            f.write(res.image)
        made += 1
        title = a2r.meta.get("title")
        line = f"{res.kind.upper()}  {path}"
        if title:
            line += f"  ({title})"
        print(line)
        if res.missing and all(res.missing.get(t) == res.sectors for t in range(TRACKS)):
            print(f"      no standard {res.sectors}-sector track read at all")
        elif res.missing:
            bad = ", ".join(f"{t}:{n}" for t, n in sorted(res.missing.items()))
            print(f"      unread sectors (track:count): {bad}")
        for note in res.notes:
            print(f"      note: {note}")
    print(f"{made} image(s) written, {failed} failed")
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
