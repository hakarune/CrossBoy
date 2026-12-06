# HID report descriptors

What `freeink::parseGamepadReportMap` is tested against.

Each file is a C header holding one descriptor as bytes, with the source of
those bytes stated in the file. That provenance line is the important part: a
descriptor whose origin nobody wrote down cannot be judged later, and two of
the three here are **constructed**, not captured.

| File | Where the bytes came from |
|---|---|
| `synthetic_gamepad.h` | Written by hand for this suite: the smallest descriptor that exercises buttons, a hat and four axes, with a report ID and a padding field. |
| `stadia_shaped.h` | **Constructed from public descriptions of the Stadia controller's HID layout, NOT captured from a device.** It is the right SHAPE -- report ID 3, 16-bit axes, a 4-bit hat with 4 bits of padding, buttons spread over two bytes -- but the exact bytes are not guaranteed to match a real pad. |
| `keyboard_only.h` | A boot-protocol keyboard descriptor, so the parser can be asked to find no gamepad in it. |

## The real Stadia descriptor is still missing

PLAN.md's **CHECKPOINT 3a** is the capture: put the Stadia in pairing mode (hold
Y + Stadia for 2 seconds, the light flashes orange), run the scan with the
serial monitor open, and send the log including the report map dump. That
descriptor lands here as `stadia.h` with its provenance line saying which
controller and which firmware, and `stadia_shaped.h` stops being the thing the
Stadia tests lean on.

**Until then, nothing here proves a Stadia works.** What the tests prove is that
the parser handles the shapes a pad of that kind uses. Those are different
claims and the suite is written not to confuse them: the Stadia-shaped tests are
named `...Shaped...` for that reason.
