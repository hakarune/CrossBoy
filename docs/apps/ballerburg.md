# Ballerburg-lite

A turn-based castle artillery duel, built clean room for CrossRetro. Two
castles face each other across a valley with a mountain between them. A shot
carrying straight across hits the mountain, so each player has to arc over it
with angle and powder, while wind pushes the ball and every shot leaves its
trace on the field. The castles are made of destructible parts: hit the king
or the powder magazine for an immediate win, or knock out both enemy cannons.

It is a lite take on the castle-duel idea of Eckhard Kruse's 1987 Ballerburg,
shorn of its economy, taxes, derricks and workers so a turn is just aim, fire
and read the result. No original code, graphics, sound or text was used.

The app lives in `src/apps_local/ballerburg/`:

- `BallerburgCore.h` / `BallerburgCore.cpp` hold the freestanding rules, shot
  physics, the central mountain, castle parts, win conditions, persistent
  trails and the computer's aim.
- `BallerburgScreens.h` / `BallerburgScreens.cpp` are freestanding Toybox screen
  builders for the menu, how-to, battlefield and result.
- `BallerburgActivity.h` / `BallerburgActivity.cpp` are the thin device layer:
  landscape orientation, input, the short delay before the computer fires, and
  the shelf.

## Landscape, and why

The battlefield is wider than it is tall. The panel turns with
`GfxRenderer::Orientation::LandscapeCounterClockwise` and returns to Portrait
in `onExit`, giving 800x480 on the X4 and X4 Pro. The field takes the full
width above a 131px control panel holding six 60px-tall buttons. The 56px
header band matches Artillery and Solitaire.

## The field and its mountain

- The world is 800x286 with flat ground at y=270. Castles are 124 wide and 100
  tall, standing on the ground at y=170, with muzzles 14 above the castle top
  (y=156) so a shot clears its own battlements. Only the opposing castle
  stops a shot; your own castle never blocks your fire.
- Every game rolls a new field from the seed. Each castle stands 8 to 100 in
  from its own edge. A smooth mountain rises between them, at least 40 clear
  of either castle, with half-width at least 70 and height from 130 to 165.
  A field is kept only if both sides can hit the enemy castle at calm wind and
  at the strongest wind both ways; otherwise it rolls again with a lower
  height ceiling, and finally falls back to the classic centred field.
- The mountain is ground, not a backdrop: a low or flat shot meets its slope
  and lands there. On the classic field every straight shot at angle 0 hits
  the mountain or the near slope regardless of powder, and rolled fields keep
  that property; the lowest angle that reaches the enemy is around 12 degrees
  or more. High arcs clear the peak and come down on the castle.
- Angle runs from 0 to 180 in steps of 2 and starts at 30 degrees. Powder runs
  from 5 to 20 in steps of 1 and starts at 10. Speed is `8.5 + 0.30 * powder`
  with gravity 0.20 per time unit and the shot stepped in quarter-time ticks.
- Wind is a signed acceleration from -8 (blows left) to +8 (blows right), with
  strength 0.003. The arrow shows direction and the number shows strength.
  Wind may change at the start of a new turn, never in flight, and a shot
  banner says when it changed.
- The last ten shots keep their full trails. The field draws older trails
  thin and the newest heaviest. A steep shot that flies off the top comes back
  down; a shot that leaves the side or runs out of steps is a miss.

## Castle parts and layouts

Each castle has seven parts: the king, two cannons (Cannon 1 and Cannon 2),
the powder magazine, the ball magazine, the treasure and the weather vane.
The parts sit in non-overlapping columns along the castle skyline so an
arcing shot can land on any of them directly.

- **King**: hit it and that side loses at once.
- **Powder magazine**: hit it and it explodes for an immediate win.
- **Cannons**: destroy both enemy cannons and that side loses at once.
  Destroying the active cannon switches to the surviving one automatically.
- **Ball magazine, treasure and weather vane**: destroyed for good, visible
  as an X mark, but they do not end the game.
- **Walls**: a hit on the castle body instead of a part costs one of six wall
  points and draws a crack. Walls are cosmetic and never open.

Three layouts move the parts around along the skyline: KEEP (the balanced
classic), TWIN TOWERS (cannons on the corners) and WIDE FORT (broad king and
fort). The right castle mirrors the left castle's layout.

## Modes and difficulty

- **PLAY COMPUTER**: you are the left castle, the computer is the right.
  - **EASY** picks a random angle from 15 to 73 and powder from 5 to 20.
  - **NORMAL** simulates every angle from 5 to 85 and every powder, takes the
    highest-value hit it finds, then nudges angle by up to one step and powder
    by up to one.
  - **HARD** takes the best simulated shot exactly. It aims for the king,
    then the powder magazine, then cannons, then smaller parts, then walls,
    and falls back to the nearest miss.
- **TWO PLAYERS** is pass and play. Player 1 is the left castle and Player 2
  is the right. The status strip names whose turn it is.

The computer's choice is deterministic from the game seed, which comes from
`toybox::seed()` on the device and is explicit in tests.

## Controls

Six controls run along the bottom:

| Button | Touch | X4 / keyboard keys |
| --- | --- | --- |
| ANGLE - | tap | Down |
| ANGLE + | tap | Up |
| POWDER - | tap | Left |
| POWDER + | tap | Right |
| CANNON 1/2 | tap | touch |
| FIRE | tap | Confirm |

On the X4 Pro the two side keys step the angle and touch carries the rest,
including CANNON; on the original X4, Left and Right step powder and Confirm
fires. A control at its limit or while the computer is thinking is drawn
disabled and registers no tap. On the computer's turn all six are disabled,
the status reads CPU TURN, and the computer fires after a short delay so the
player sees the turn pass before the shot lands.

Back from a game returns to the menu, and Back from the menu leaves the app.
The menu uses Up/Down and Confirm or tap, as do the how-to pages. HOW TO PLAY
has four pages covering controls, the mountain and wind, win conditions, and
modes and layouts.

## Screens

- **Menu**: PLAY COMPUTER, DIFFICULTY (cycles EASY, NORMAL, HARD), CASTLE
  (cycles KEEP, TWIN TOWERS, WIDE FORT), TWO PLAYERS and HOW TO PLAY.
- **How to play**: four pages of rules and controls.
- **Battlefield**: header with mode and difficulty, the field with ground,
  mountain, trails, castles, destructible parts, wind vane, shot banner, wind
  arrow, status strip with turn/angle/powder/wind, and the six buttons.
- **Result**: winner headline, why the game ended, mode and layout, shots and
  hits per side, and PLAY AGAIN / DONE.

## Tests

- `host-tests/ballerburg/run.sh` builds the freestanding core and checks the
  opening position, every layout's parts, clamped controls, cannon selection,
  the mountain blocking flat shots, wind moving shots both ways, trails, every
  part being hittable from both sides in all three layouts, king/powder/cannon
  wins, wall and minor-part hits, wind changing only at turn boundaries, CPU
  aim and determinism, and rolled fields staying clear and playable.
- `host-tests/ui/` renders the menu, four how-to pages, battlefield states
  including disabled controls and the computer turn, the mountain, hit banners
  and wind arrows, and the result screens, checking labels fit and taps route.

Not yet run on hardware.
