# CrossBoy

Game Boy emulation, BLE gamepad support and a Turbo refresh mode for the
Xteink X4 Pro, on top of CrossPlay, on top of CrossPoint Reader.

These four files are CrossBoy's own documentation. Everything else in `docs/`
is inherited and describes the reader.

| File | Read it when |
| --- | --- |
| [building.md](building.md) | setting up a machine, running the gate, flashing |
| [upstreams.md](upstreams.md) | merging from upstream, or asking who wrote something |
| [changes.md](changes.md) | finding out what this fork did and did not do |
| [agents.md](agents.md) | before letting an AI assistant edit this tree |

And at the tree root:

| File | What |
| --- | --- |
| [PLAN.md](../../PLAN.md) | the original brief, kept as written |
| [PROGRESS.md](../../PROGRESS.md) | per-item status and everything deferred to a build machine |
| [CHECKPOINTS.md](../../CHECKPOINTS.md) | the hardware checklist, in flashing order |
| [THIRD-PARTY-NOTICES.md](../../THIRD-PARTY-NOTICES.md) | licences and attribution |
| [LOCAL_SCOPE.md](../../LOCAL_SCOPE.md) | what this fork owns, overriding `SCOPE.md` |

## Three things worth knowing immediately

1. **None of the device code has ever been compiled.** It was written in
   Termux on Android, where no ESP32 toolchain exists. Everything freestanding
   is tested; the device glue is not. Expect errors on the first `pio run`.
2. **Turbo drives the panel outside its rated limits** and may shorten the
   screen's life. It is off by default, resets to off at every boot, arms only
   on the emulator screen, and refuses any panel but the one it was validated
   against.
3. **Ink-boy did not write the emulation.** Peanut-GB (Mahyar Koshkouei) is the
   origin, with Walnut-CGB (Mr. Paul) adding colour and parts from SameBoy
   (Lior Halphon). Ink-boy is where they reached this tree from.
   See [upstreams.md](upstreams.md).
