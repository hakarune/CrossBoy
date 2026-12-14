# Icon testing -- shelf icon replacements

Rendered every shelf icon in `src/apps_local/ui/ToyboxIcons.h` (via
`Shelf.cpp`'s `kGames`/`kApps` tables) at 32px, 1-bit, and reviewed the lot.
Nothing in the firmware tree was touched; everything here is candidate
material only.

## Icons judged odd at 32px

| App | Current icon | What is wrong on e-ink |
| --- | --- | --- |
| BATTLESHIP | Lucide `ship` | Hull, rigging and waves blob into one mass; reads as an iron, not a boat. |
| SEA SALT | Lucide `origami` | A scribble; the folded-crane silhouette does not survive 1-bit downscaling and says nothing about the sea. |
| INSIDER | Lucide `venetian-mask` | The mask's two top bumps and pointed chin render as a second heart -- it collides with HEARTS' `heart` one row away. |
| YAHTZEE | unknown (source SVG lost, see the warning in `tools_local/toybox/icons.txt`) | Reads as a text document with list rows; collides with NOTES' list mark, and a dice game deserves dice. Also the only shelf icon that cannot be regenerated. |
| TRIVIA | Lucide `brain` | The brain's folds fill in at one bit; `icons.txt` itself rejects `brain` for murdle_motives as "detail that fills in", yet TRIVIA wears it. |

Borderline, left alone: HANGMAN (gallows + figure reads a little like a door
and a person), KNUCKLEBONES (busy pips), SUDOKU (`hash` is generic but clear),
WEATHER (`cloud-sun` is slightly mushy but instantly readable).

## What is in each folder

Two candidates per app, each as SVG source plus a 32x32 1-bit bitmap
(black ink on white), named `<app>-mine` and `<app>-online`:

- `*-mine.svg` / `*-mine.png` -- drawn for this review in the shelf's Lucide
  line style (24px grid, 2px stroke), so it drops into
  `tools_local/toybox/custom/` alongside `tictactoe.svg` and friends.
- `*-online.svg` / `*-online.png` -- a third-party icon found online, unmodified
  except for nothing (the SVG is the fetched original; the PNG is that SVG
  rasterized inverted to ink-on-paper). All five come from
  [game-icons.net](https://game-icons.net), each **CC BY 3.0** -- free to use,
  attribution required (see below).

| App | Online source | Author | License |
| --- | --- | --- | --- |
| battleship | `cathelineau/battleship` | Cathelineau | CC BY 3.0 |
| seasalt | `lorc/waves` | Lorc | CC BY 3.0 |
| insider | `delapouite/carnival-mask` | Delapouite | CC BY 3.0 |
| yahtzee | `delapouite/rolling-dices` | Delapouite | CC BY 3.0 |
| trivia | `delapouite/idea` | Delapouite | CC BY 3.0 |

If any `-online` icon is adopted, add its author to the repo's attribution
 somewhere durable (e.g. this folder's README or the app's header comment) --
CC BY 3.0 does not require it to sit in the icon file itself, but it must
ship somewhere. The `-mine` icons have no license constraint.

## Rasterization

The PNGs were produced with Inkscape + ImageMagick:

```sh
# line-style SVGs (-mine):
inkscape --export-type=png --export-filename=big.png --export-width=512 x-mine.svg
magick big.png -alpha off -background white -colorspace gray \
  -resize 32x32 -threshold 55% x-mine.png

# game-icons SVGs (-online, white-on-black originals):
magick big.png -alpha off -negate -colorspace gray \
  -resize 32x32 -threshold 55% x-online.png
```

## If one is adopted

Add a line to `tools_local/toybox/icons.txt` (pointing `custom/` style paths
at the chosen SVG for the `-mine` ones) and regenerate
`src/apps_local/ui/ToyboxIcons.h` with
`./tools_local/toybox/gen_toybox_icons.sh` -- noting that file's warning about
`icon_yahtzee_32`, whose source is not in the manifest: adopting a YAHTZEE
replacement also fixes the only icon the pipeline cannot currently rebuild.
Splice the other new icons in by hand the way seasalt's were, or regenerate to
a scratch file and merge.
