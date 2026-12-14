#!/usr/bin/env python3
"""Tests for tools_local/apple2/a2r2disk.py, on A2R files built here.

A disk image is laid out the way the emulator's DiskII::nibblizeTrack lays it
out (with real 10-bit sync bytes), turned into flux with a drifting drive speed
and jitter, and packed as A2R 3.x and 2.x. The converter has to give the image
back, sector for sector.
"""
import contextlib
import io
import os
import random
import struct
import sys
import tempfile
import zipfile

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(HERE, "..", "..", "tools_local", "apple2"))
import a2r2disk as a  # noqa: E402

checks = 0
failed = 0


def check(ok, label, detail=""):
    global checks, failed
    checks += 1
    if not ok:
        failed += 1
        print(f"FAIL a2r  {label}  {detail}")


# --- building A2R files -----------------------------------------------------------

def encode62(data):
    """A port of DiskII::encode62, so the tool is checked against the emulator's
    own encoding and not against itself."""
    def r2(v):
        return ((v & 1) << 1) | ((v & 2) >> 1)
    buf = []
    for k in range(86):
        v = r2(data[k] & 3) | (r2(data[k + 86] & 3) << 2)
        if k + 172 < 256:
            v |= r2(data[k + 172] & 3) << 4
        buf.append(v)
    buf += [d >> 2 for d in data]
    out, prev = [], 0
    for v in buf:
        out.append(a.WRITE62[(v ^ prev) & 0x3F])
        prev = v
    out.append(a.WRITE62[prev & 0x3F])
    return out


def encode53(data):
    """A port of DiskII::encode53 (DOS 3.2's 5-and-3 data field)."""
    three, five = [0] * 154, [0] * 256
    for c in range(51):
        i = 50 - c
        b = data[c * 5:c * 5 + 5]
        for j in range(5):
            five[j * 51 + i] = b[j] >> 3
        three[i] = (b[0] & 7) << 2 | ((b[3] >> 2) & 1) << 1 | ((b[4] >> 2) & 1)
        three[51 + i] = (b[1] & 7) << 2 | ((b[3] >> 1) & 1) << 1 | ((b[4] >> 1) & 1)
        three[102 + i] = (b[2] & 7) << 2 | (b[3] & 1) << 1 | (b[4] & 1)
    five[255] = data[255] >> 3
    three[153] = data[255] & 7
    out, prev = [], 0
    for v in three[::-1] + five:
        out.append(a.WRITE53[(v ^ prev) & 0x1F])
        prev = v
    out.append(a.WRITE53[prev & 0x1F])
    return out


def track_bits(image, t, corrupt=None, thirteen=False):
    """Bit cells of one revolution. corrupt=(sector) spoils that data field.
    With `thirteen`, a DOS 3.2 track of 13 5-and-3 sectors from a .d13 image."""
    bits = []

    def byte(v):
        bits.extend((v >> k) & 1 for k in range(7, -1, -1))

    def sync(n):
        for _ in range(n):
            byte(0xFF)
            bits.extend((0, 0))

    def b44(v):
        byte((v >> 1) | 0xAA)
        byte(v | 0xAA)

    sync(48)
    for pos in range(13 if thirteen else 16):
        s = pos * 10 % 13 if thirteen else pos
        for v in (0xD5, 0xAA, 0xB5 if thirteen else 0x96):
            byte(v)
        for v in (254, t, s, 254 ^ t ^ s):
            b44(v)
        for v in (0xDE, 0xAA, 0xEB):
            byte(v)
        sync(6)
        for v in (0xD5, 0xAA, 0xAD):
            byte(v)
        if thirteen:
            o = (t * 13 + s) * 256
            field = encode53(image[o:o + 256])
        else:
            o = (t * 16 + a.DOS_ORDER[s]) * 256
            field = encode62(image[o:o + 256])
        if corrupt == s:
            field[100] = 0xAB if field[100] != 0xAB else 0xAD
        for v in field:
            byte(v)
        for v in (0xDE, 0xAA, 0xEB):
            byte(v)
        sync(27)
    while len(bits) < 50000:
        sync(1)
    return bits


def flux(bits, tick_ns, revs, rng, speed):
    """Transition spacings for `revs` turns starting at a random point, and the
    rotation length in ticks."""
    cell = a.CELL_NS / tick_ns * speed
    start = rng.randrange(len(bits))
    total = int(len(bits) * revs)
    out = bytearray()
    gap = 0
    for i in range(total):
        gap += 1
        if bits[(start + i) % len(bits)]:
            d = int(round(gap * cell * (1 + rng.uniform(-0.06, 0.06))))
            if rng.random() < 0.0005:
                out.append(2)  # a glitch: a tiny spurious transition
                d -= 2
            while d >= 255:
                out.append(255)
                d -= 255
            out.append(d)
            gap = 0
    return bytes(out), int(len(bits) * cell)


def a2r3(tracks, meta=None):
    info = struct.pack("<B32sBBBB", 1, b"test".ljust(32), 1, 0, 0, 0)
    rw = bytearray(struct.pack("<BI", 1, 62500) + bytes(11))
    for loc, data, rot in tracks:
        rw += struct.pack("<BBHB", 0x43, 1, loc, 1) + struct.pack("<I", rot) + struct.pack("<I", len(data)) + data
    rw += b"X"
    out = b"A2R3\xff\x0a\x0d\x0a" + b"INFO" + struct.pack("<I", len(info)) + info
    out += b"RWCP" + struct.pack("<I", len(rw)) + bytes(rw)
    if meta:
        m = "".join(f"{k}\t{v}\n" for k, v in meta.items()).encode()
        out += b"META" + struct.pack("<I", len(m)) + m
    return out


def a2r2(tracks):
    info = struct.pack("<B32sBBB", 1, b"test".ljust(32), 1, 0, 0)
    st = bytearray()
    for loc, data, rot in tracks:
        st += struct.pack("<BBII", loc, 1, len(data), rot) + data
    st += b"\xff"
    return (b"A2R2\xff\x0a\x0d\x0a" + b"INFO" + struct.pack("<I", len(info)) + info
            + b"STRM" + struct.pack("<I", len(st)) + bytes(st))


def a2r1(tracks, meta):
    """The 1.x layout as found in real files: eight unexplained bytes, then
    big-endian DATA and INFO chunks."""
    data = bytearray()
    for loc, d, rot in tracks:
        data += struct.pack(">BBII", loc, 1, len(d), rot) + d
    data += b"\xff"
    info = "".join(f"{k}\t{v}\n" for k, v in meta.items()).encode()
    return (b"A2R1\xff\x0a\x0d\x0a" + bytes.fromhex("01008d00a5010000")
            + b"DATA" + struct.pack(">I", len(data)) + bytes(data)
            + b"INFO" + struct.pack(">I", len(info)) + info)


def build(image, version, rng, speed=1.0, corrupt=None, half_tracks=False, thirteen=False):
    tick = 62.5 if version == 3 else 125.0
    tracks = []
    for t in range(35):
        bits = track_bits(image, t, corrupt[1] if corrupt and corrupt[0] == t else None, thirteen)
        data, rot = flux(bits, tick, 1.25, rng, speed)
        tracks.append((t * 4, data, rot))
        if half_tracks and t < 34:
            tracks.append((t * 4 + 2, data[:2000], rot))
    if version == 1:
        return a2r1(tracks, {"title": "Old Disk"})
    return a2r3(tracks, {"title": "Test Disk"}) if version == 3 else a2r2(tracks)


# --- the checks ---------------------------------------------------------------------

def main():
    rng = random.Random(1979)
    image = bytes(rng.randrange(256) for _ in range(a.DSK_BYTES))

    for version, speed in ((3, 1.0), (3, 1.03), (2, 0.98), (1, 1.01)):
        blob = build(image, version, rng, speed)
        res = a.convert(a.parse_a2r(blob))
        check(res.kind == "dsk", f"A2R{version} at speed {speed} comes out as .dsk", f"missing {res.missing}")
        check(res.image == image, f"A2R{version} at speed {speed} gives the image back byte for byte")

    old = a.parse_a2r(build(image, 1, rng))
    check(old.version == 1 and old.meta.get("title") == "Old Disk", "A2R1 metadata is read from its INFO chunk")
    clean = a.convert(old)
    check(clean.notes == [], "a clean disk gets no notes", str(clean.notes))

    # One spoiled sector: a .nib, and the rest of the disk still reads in it.
    blob = build(image, 3, rng, corrupt=(17, 5), half_tracks=True)
    p = a.parse_a2r(blob)
    check(p.meta.get("title") == "Test Disk", "META title is read")
    res = a.convert(p)
    check(res.kind == "nib", "a disk with an unreadable sector becomes a .nib")
    check(res.missing == {17: 1}, "the unreadable sector is reported", str(res.missing))
    check(len(res.image) == a.NIB_BYTES, ".nib is 35 tracks of 6656 bytes")
    check(any("half/quarter" in n for n in res.notes), "half-track captures are reported")
    whole = 0
    for t in range(35):
        trk = res.image[t * a.NIB_TRACK:(t + 1) * a.NIB_TRACK]
        found = a.find_sectors(trk + trk, t)  # doubled: a sector may span the seam
        good = all(found.get(s) == image[(t * 16 + a.DOS_ORDER[s]) * 256:][:256]
                   for s in found)
        whole += len(found) == 16 and good
    check(whole == 34, "every other .nib track holds all 16 sectors intact", f"{whole}/34")

    forced = a.convert(p, "dsk")
    check(len(forced.image) == a.DSK_BYTES and forced.image != image, "--dsk writes a .dsk with the bad sector zeroed")
    o = (17 * 16 + a.DOS_ORDER[5]) * 256
    check(forced.image[o:o + 256] == bytes(256), "the unread sector is zeros")
    check(forced.image[:o] == image[:o], "the sectors before it are intact")

    # A 13-sector DOS 3.2 disk: a .d13, byte for byte, and a note on the ROM.
    image13 = bytes(rng.randrange(256) for _ in range(a.D13_BYTES))
    zeros = bytes(256)
    check(a.decode53(encode53(zeros)) == zeros and encode53(zeros) == [0xAB] * 411,
          "5-and-3 zeros are $AB throughout, as DOS 3.2 writes them")
    res = a.convert(a.parse_a2r(build(image13, 3, rng, 1.02, thirteen=True)))
    check(res.kind == "d13" and res.image == image13, "a 13-sector disk comes out as a .d13, byte for byte",
          f"{res.kind} missing {res.missing}")
    check(any("13-sector" in n for n in res.notes), "a 13-sector disk says which boot ROM it needs")
    res = a.convert(a.parse_a2r(build(image13, 2, rng, corrupt=(3, 7), thirteen=True)))
    check(res.kind == "nib" and res.missing == {3: 1}, "a 13-sector disk with a bad sector is a .nib, the sector named",
          f"{res.kind} {res.missing}")
    forced = a.convert(a.parse_a2r(build(image13, 2, rng, corrupt=(3, 7), thirteen=True)), "dsk")
    o = (3 * 13 + 7) * 256
    check(forced.kind == "d13" and forced.image[o:o + 256] == zeros and forced.image[:o] == image13[:o],
          "--dsk on a 13-sector disk writes a .d13 with the bad sector zeroed")

    # Files, zips and names.
    def run(argv):
        with contextlib.redirect_stdout(io.StringIO()):
            return a.main(argv)

    with tempfile.TemporaryDirectory() as tmp:
        z = os.path.join(tmp, "Game.zip")
        good = build(image, 3, rng)
        with zipfile.ZipFile(z, "w") as zf:
            zf.writestr("Game - Disk 1.a2r", good)
            zf.writestr("Game - Disk 2.a2r", good)
            zf.writestr("readme.txt", "x")
            zf.writestr("__MACOSX/._Game - Disk 1.a2r", "junk")
        out = os.path.join(tmp, "out")
        rc = run([z, "--out", out])
        names = sorted(os.listdir(out))
        check(rc == 0 and names == ["Game - Disk 1.dsk", "Game - Disk 2.dsk"], "a zip of two disks gives two images", str(names))
        run([z, "--out", out])
        check(sorted(os.listdir(out)) == names, "existing images are not replaced without --force")
        bad = os.path.join(tmp, "bad.a2r")
        with open(bad, "wb") as f:
            f.write(b"not an a2r at all")
        check(run([bad, "--out", out]) == 1, "a file that is not A2R fails cleanly")

    check(a.safe_stem('dir/My: "Game"?.a2r') == "My_ _Game__", "unsafe characters are replaced", a.safe_stem('dir/My: "Game"?.a2r'))
    check(len(a.safe_stem("x" * 200 + ".a2r")) + 4 <= 64, "long names fit the app's 64-character limit")
    long_a = a.safe_stem("Andrew Tobias Managing Your Money (Disk 1) (Unknown) (Side A).a2r")
    long_b = a.safe_stem("Andrew Tobias Managing Your Money (Disk 1) (Unknown) (Side B).a2r")
    check(long_a != long_b and long_b.endswith("(Side B)") and len(long_b) <= 56, "long names keep their disk and side", long_b)
    very = a.safe_stem("A" * 70 + " (Disk 12) (Side B).a2r")
    check(very.endswith("(Disk 12) (Side B)") and len(very) <= 56, "a very long title is cut, not its disk number", very)
    alt_a = a.safe_stem("Andrew Tobias Managing Your Money - Disk 3, Side A (Alt 2) (Unknown).a2r")
    alt_b = a.safe_stem("Andrew Tobias Managing Your Money - Disk 3, Side B (Alt 2) (Unknown).a2r")
    check(alt_a != alt_b and "Side B" in alt_b and alt_b.endswith("(Alt 2)") and len(alt_b) <= 56,
          "a side named in the title survives the cut", alt_b)
    bard = a.safe_stem("Bard's Tale II, The - The Destiny Knight (USA) (Disk 1) (Character Disk).a2r")
    check(bard.endswith(" (Disk 1) (Character Disk)") and "A)" not in bard and len(bard) <= 56,
          "the tail loses whole groups, never half of one", bard)
    taken = set()
    names = [a.unique_stem("Game", taken), a.unique_stem("game", taken), a.unique_stem("Game", taken)]
    check(names == ["Game", "game (2)", "Game (3)"], "names never collide within a run", str(names))
    check(a.safe_stem(".hidden.a2r") == "hidden", "a leading dot is dropped, or the app would hide the disk")
    check(a.flux_deltas(bytes([255, 255, 10, 7, 255, 0])) == [520, 7, 255], "255 continues a spacing, as the spec says")

    check(a.machine_notes({"requires_machine": "2|2+|2e", "requires_ram": "48K"}) == [], "a II+ disk gets no machine note")
    n = a.machine_notes({"requires_machine": "2e|2c|2gs", "requires_ram": "128K"})
    check(len(n) == 2 and "IIE" in n[0] and "128KB" in n[1], "a IIe-only 128K disk is flagged", str(n))
    print(f"a2r: {checks} checks, {failed} failed")
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
