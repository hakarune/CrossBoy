"""Writes a small Anki-shaped collection for host-tests/flashcards.

Only the columns the importer reads matter (notes.flds, cards.nid, cards.ord),
but the tables carry Anki's full column lists so field positions match a real
collection. The counts below are asserted by test_flashcards.cpp.
"""
import sqlite3
import sys

out = sys.argv[1]
db = sqlite3.connect(out)
db.execute("PRAGMA journal_mode=OFF")
db.execute("DROP TABLE IF EXISTS col")
db.execute("DROP TABLE IF EXISTS notes")
db.execute("DROP TABLE IF EXISTS cards")
db.execute("CREATE TABLE col (id integer primary key, crt integer)")
db.execute(
    "CREATE TABLE notes (id integer primary key, guid text, mid integer, mod integer, usn integer,"
    " tags text, flds text, sfld integer, csum integer, flags integer, data text)")
db.execute(
    "CREATE TABLE cards (id integer primary key, nid integer, did integer, ord integer, mod integer,"
    " usn integer, type integer, queue integer, due integer, ivl integer, factor integer, reps integer,"
    " lapses integer, left integer, odue integer, odid integer, flags integer, data text)")
db.execute("INSERT INTO col VALUES (1, 0)")

notes = []
cards = []
card_id = 1000
# 300 basic notes, one card each.
for n in range(300):
    notes.append((n + 1, "front %d<br>line" % n, "back &amp; %d" % n))
    cards.append((card_id, n + 1, 0)); card_id += 1
# 20 "and reversed" notes: two cards.
for n in range(300, 320):
    notes.append((n + 1, "word %d" % n, "meaning %d" % n))
    cards.append((card_id, n + 1, 0)); card_id += 1
    cards.append((card_id, n + 1, 1)); card_id += 1
# 5 cloze notes with two holes.
for n in range(320, 325):
    notes.append((n + 1, "The {{c1::cat::animal}} sat on the {{c2::mat}}.", "extra %d" % n))
    cards.append((card_id, n + 1, 0)); card_id += 1
    cards.append((card_id, n + 1, 1)); card_id += 1
# One long note, which spills onto overflow pages.
notes.append((326, "long " + "x" * 9000, "end"))
cards.append((card_id, 326, 0)); card_id += 1
# One image occlusion note, which is skipped.
notes.append((327, "0123456789abcdef0123456789abcdef-ao-1", "<img src=a.png>", "mask", "x", "y"))
cards.append((card_id, 327, 0)); card_id += 1

for note in notes:
    nid = note[0]
    flds = "\x1f".join(note[1:])
    db.execute("INSERT INTO notes VALUES (?, 'g', 1, 0, 0, '', ?, '', 0, 0, '')", (nid, flds))
for cid, nid, ordinal in cards:
    db.execute("INSERT INTO cards VALUES (?, ?, 1, ?, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, '')",
               (cid, nid, ordinal))
db.commit()
db.close()
