# Artillery

A turn-based cannon duel, built clean room for CrossRetro. Two castles face
each other across a valley. Each player sets an angle and a powder charge, the
wind pushes the shot, and every shot leaves its arc on the field. A castle
takes three hits to destroy.

The app lives in `src/apps_local/artillery/`:

- `ArtilleryCore.h` / `ArtilleryCore.cpp` hold the freestanding rules, shot
  physics, wind, castle damage, the persistent trails and the computer's aim.
- `ArtilleryScreens.h` / `ArtilleryScreens.cpp` are freestanding Toybox screen
  builders for the menu, how-to, battlefield and result.
- `ArtilleryActivity.h` / `ArtilleryActivity.cpp` are the thin device layer:
  landscape orientation, input, the short delay before the computer fires, and
  the shelf.

## Landscape, and why

The old game ran on a 4:3 monitor with the battlefield wider than it was tall.
The X4 and X4 Pro panels are 480x800 portrait, so the app turns the panel with
`GfxRenderer::Orientation::LandscapeCounterClockwise` and puts it back in
`onExit`. In landscape the panel is 800x480: the battlefield gets almost the full width
(766px after the gutter and control strip), which leaves room for long arcs and
two castles side by side, and the control strip has room for five 148x60
buttons along the bottom. A portrait
layout would squeeze the castles together and leave a narrow column for the
trajectories.

All four screens share the landscape orientation and the 56px header band
Solitaire uses. The field is laid out with a 12px gutter below the header rule
and scales to the panel, so the same builders work on the larger EEGO panel.

## Rules

- The world is 800x286. The left castle is at x=24..136 and the right castle
  at x=664..776, with the ground at y=270 and the muzzle at y=176. Castles
  start with three hit points each.
- Angle runs from 5 to 85 degrees; powder runs from 5 to 100. Both move in
  steps of 5 and start at 45 degrees and 60 powder. With no wind the opening
  shot is a hit, so the controls teach the arc before the wind pushes it.
- A shot is simulated one tick at a time. Wind is a signed acceleration from
  -8 (left) to +8 (right). The wind arrow points the direction it blows and
  the number beside it is its strength.
- Wind is rolled at the start of a new turn, sometimes, and changes only then.
  It never changes in flight or between a turn's setting changes. If the wind
  changes, the game marks it so and the shot banner says so.
- The last twelve shots keep their full trail. The field draws older trails
  thinner and the newest trail heaviest. Points above the top of the field are
  skipped so a steep arc leaves the field and reappears on its way down.
- A hit lowers the target castle's hit points by one. At zero the castle is
  destroyed and the shooter wins. A shot that hits the ground short, or leaves
  the side of the field, is a miss. Castles show three pips, one per remaining
  hit point, and take a crack per hit.

## Modes and difficulty

- **PLAY COMPUTER** is one player (left) against the computer (right).
  - **EASY** picks a random angle from 15 to 70 and powder from 20 to 90,
    without looking at wind or range.
  - **NORMAL** solves the shot exactly for the current wind, then adds an error
    of up to two angle steps and two powder steps.
  - **HARD** searches every allowed angle and powder and takes the hit closest
    to the centre of the enemy castle. It is accurate but not impossible: the
    player opens and can win by hitting three times.
- **TWO PLAYERS** is pass and play. Player 1 is the left castle and Player 2
  is the right castle. The status strip names whose turn it is.

The computer searches 340 angle and powder combinations by simulating each
shot, then takes or perturbs the best. It is deterministic from the game seed,
which comes from `toybox::seed()` on the device and is explicit in tests.

## Controls

The screen has five buttons along the bottom:

| Button | Touch | X4 key |
| --- | --- | --- |
| ANGLE - | tap | Down |
| ANGLE + | tap | Up |
| POWDER - | tap | Left |
| POWDER + | tap | Right |
| FIRE | tap | Confirm |

A button at its limit (angle at 5 or 85, powder at 5 or 100) is drawn disabled
and registers no hit, so a tap never does nothing silently. On the computer's
turn all five are disabled and the status reads CPU THINKING; the computer
fires after a short delay so the turn is visible before its shot lands.

Back from a game returns to the menu, and Back from the menu leaves the app.
On the menu, Up and Down move the highlighted row and Confirm opens it, so the
X4 can play without touch. HOW TO PLAY pages with Up/Down and Confirm. On the
X4 Pro the side keys step the angle and the touch screen carries the rest; Back
is the usual left-edge swipe or the header chevron.

The header chevron is added by Toybox's shared header band and reaches
`Button::Back` through `HeaderBackTapTarget`, the same door as the key and
swipe.

## Screens

- **Menu**: PLAY COMPUTER, DIFFICULTY (cycles EASY, NORMAL, HARD), TWO PLAYERS
  and HOW TO PLAY, with a short rule line above the list.
- **How to play**: three pages covering the controls, the wind and trails, and
  the three-hit castles and modes.
- **Battlefield**: header with mode and difficulty, the field with ground,
  castles, cannons, hit pips, cracks, trails and the wind arrow, a status strip
  with turn/angle/powder/wind, and the five buttons. A shot banner reports the
  last result and whether the wind changed.
- **Result**: winner headline, CASTLE DESTROYED, mode and difficulty, shots and
  hits per side, and PLAY AGAIN / DONE.

## Clean-room note

The app was written from the description of the original 1989 Mac shareware
game's mechanics: a turn-based artillery duel with angle and powder, wind that
changes between turns, shot arcs kept on screen, three difficulty levels, a
two-player mode, and castles that need several hits. No original binary, art,
sound, text or source was used or included.

## Tests

- `host-tests/artillery/run.sh` builds the freestanding core at -O2 and checks
  the opening position, clamped controls, the default hit from both sides, wind
  direction, three-hit destruction, wind changing only at turn boundaries, the
  trail ring, difficulty hit-rate ordering (EASY < NORMAL < HARD, HARD always
  hits), deterministic CPU choices, and that an off-field shot scores a miss.
- `host-tests/ui/` renders the menu, how-to pages, battlefield states (including
  the disabled buttons and computer turn), wind arrows both ways, and result
  screen through the chrome probe and tap routing.

Not yet run on hardware.
