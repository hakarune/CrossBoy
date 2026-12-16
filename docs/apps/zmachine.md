# Text Adventure

A Z-machine interpreter for Infocom-style story files, in
`src/apps_local/zmachine/`. It runs versions 3, 5 and 8, which is what the
`.z3`, `.z5` and `.z8` stories in `/Games/ZMachine/` are, plus `.dat`, the name
some releases gave a V3 or V5 story. The header decides the version, not the
extension.

## The story list

Stories are listed a page at a time. A list longer than one page has **< PREV**
and **NEXT >** buttons at the bottom, with the page number between them; the
side keys (Down for the next page) and a vertical swipe (up for the next page)
turn it too. On the X4, which has no touch screen, Left and Right move a
highlight up and down the list, turning the page at its edges, and Confirm
opens the highlighted story (the first on the page if none is highlighted).

## The screen

The lower window is a scrolling transcript in the reader font. A tap on the
command bar opens the on-screen keyboard; the transcript is not cleared when it
does, so typing survives any amount of story output. The eight chips above the
bar run the commands a player reaches for most: LOOK, INV, N, S, E, W, WAIT and
AGAIN. The physical Up and Down keys, and a vertical swipe, scroll the
transcript; neither changes the story.

Version 3 gets the status line the game does not draw itself: the room on the
left, score and moves on the right, or the clock for a game that calls itself a
time game. Version 5 and 8 draw their own status and menus in the upper window,
which is fixed lines above the transcript. The app redraws once per turn, never
per character.

## Saving

`SAVE` and `RESTORE` in the story write Quetzal (`.qzl`) files beside it, named
after the whole story file: `Zork.z5` saves as `Zork.z5.qzl`. The interpreter
also writes `Zork.z5.auto.qzl` when the app closes or the device sleeps, and resumes
from it the next time that story is opened. The autosave keeps the read
instruction pending and restores the transcript and upper window, so a resume
asks for the next command and looks as it did. A story with no autosave opens
at its beginning.

## Memory and the core

The story, its pristine dynamic-memory copy, the save scratch and the
interpreter object itself are allocated in PSRAM. Story files up to 512KB are
accepted. The interpreter core is freestanding C++17: no Arduino, no renderer,
no SD card. That is what lets `host-tests/zmachine/` run it on a PC with story
files it generates itself, so no copyrighted story file is in the tree.

## Limits

The interpreter implements the standard V3/V5/V8 opcodes for text, objects,
properties, the dictionary, the stack, the screen windows and saves. Sound,
pictures, mouse input, menus and the V6 window model are not implemented; a
story that needs them still runs, ignoring the effect. `catch`/`throw` are not
implemented, and `save_undo`/`restore_undo` report failure rather than keeping a
second copy of dynamic memory in RAM. Characters from the Unicode translation
table are shown as readable ASCII approximations, so accented letters lose
their marks on the one-bit panel.
