#pragma once

// What the File Transfer screen shows for LocalSend: one line naming the device
// while it waits, and a full body for an incoming offer, its progress and its
// result. Kept out of CrossPointWebServerActivity so that upstream file only
// gains calls, not layout.

class GfxRenderer;
class MappedInputManager;

namespace localsend {

class Receiver;

// Whether the receiver needs the screen body instead of the portal's QR codes.
bool wantsScreen(const Receiver& receiver);

// The full body, from `top` down, with its own button hints.
void drawScreen(GfxRenderer& renderer, const MappedInputManager& input, const Receiver& receiver, int top);

// "LocalSend: SPIKY GRIM BEARD", centred just above the button hints.
void drawIdleLine(GfxRenderer& renderer, const Receiver& receiver);

// Accept / Decline / OK while the body is up. True when it consumed the press,
// so the caller does not also treat Back as leaving the screen.
bool handleInput(MappedInputManager& input, Receiver& receiver);

}  // namespace localsend
