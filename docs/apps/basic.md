# BASIC

A Microsoft-style BASIC interpreter for classic type-in programs, written for
CrossRetro. Everything the language needs lives in `src/apps_local/basic/` and
is freestanding C++: no Arduino, no renderer, no storage. The host test runs
whole programs through it on a PC and compares the output byte for byte.

## What it runs

The dialect is the one printed in the books of the late 1970s and early 1980s:
line numbers, PRINT with `;` `,` TAB and SPC, INPUT, LET, IF...THEN with a line
number or a statement, GOTO, GOSUB and RETURN, FOR...NEXT with STEP, ON...GOTO
and GOSUB, DIM, DATA/READ/RESTORE, DEF FN, END and STOP, REM, string variables
and the string functions (LEFT$, MID$, RIGHT$, LEN, STR$, VAL, CHR$, ASC), the
numeric functions (INT, ABS, SGN, SQR, RND, SIN, COS, TAN, ATN, LOG, EXP), `:`
between statements on a line, and AND/OR/NOT with Microsoft's bitwise
32-bit semantics. Relational operators yield -1 and 0. PRINT formats numbers
the way MS BASIC did: a leading space for positives, at most six significant
digits, and scientific notation past the fixed range.

It also reads the DEC dialect of the 1973 *101 BASIC Computer Games*: keywords
crunched together (`FORI=1TO9STEP2`, `IFM<7THEN130`), `IF X GOTO 100` without
THEN, `!` and REMARK comments, RANDOM, `[ ]` subscripts, `#` for not-equal, a
`%` on a number, a full stop after the line number, line numbers to 99999,
`GO SUB`, a DEF FN below the line that calls it, `R,M=0` assigning several at
once, a DIM run a second time with the same shape, CHANGE between a string and
an array of codes, and MAT READ, MAT ZER and MAT CON. A GOTO to a line that is
not there runs on from the next line, the way DEC BASIC did. Listings that need
files (OPEN ... AS FILE), HP's `INPUT $A`, statement modifiers (`X=0 FOR I=1 TO
9`) or `ON ERROR` still stop with an error, and so do the misprints the scanned
listings carry (`FOR K=1 TO ?`).

Programs are plain text `.bas` files in `/Games/BASIC/` on the card, or in a
folder one level inside it (`/Games/BASIC/101 Games/`), up to 400 in all. The
interpreter tokenises every line at load, so a run executes from tokens, and it
keeps the program, the tokens and every variable in PSRAM through an allocator
hook. Four small demo programs (a number guess, a dice game, a times-table
drill, a prime sieve) are built in, all written for this app, so an empty card
still opens something.

## The screen

A 40-column terminal over a ring of 120 committed lines, drawn a glyph a cell.
E-ink refresh is slow, so the terminal is repainted only when the program
waits for INPUT, ends, errors, or is broken; a loop printing forever never
repaints, and the BREAK button (Confirm while running) is what stops it.
When the program does wait for INPUT, the keyboard does not open straight
away: the terminal -- with the instructions the program just printed -- stays
readable, and Confirm opens the keyboard to type the answer; the side keys
scroll the transcript while you wait. Cancelling the keyboard breaks the
program, which is the only way to BREAK out of a waiting INPUT.
Errors print as `?SYNTAX ERROR IN 120` and land back on the picker rather than
stopping the device. The side keys also scroll the transcript back after a
run, a line a press, and a vertical swipe moves it a screen at a time. On the
list a
vertical swipe turns a page, and the foot shows where you are (`21-40 OF 112`).

## Testing

`host-tests/basic/run.sh` compiles the interpreter and the terminal against a
string-capturing sink and runs fixture programs, comparing exact output: every
statement and function above, operator precedence, the number-formatting rules,
FOR edge cases (zero and negative STEP, the loop variable after NEXT), nested
GOSUB, and the error messages.

## What it does not do

No networking of any kind, and no program editor on the device: a program is a
file on the card. Type-in listings from the books are copyrighted, so nothing
from them ships with the app.
