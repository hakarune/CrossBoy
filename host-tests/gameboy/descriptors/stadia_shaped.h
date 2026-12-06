#pragma once
// A Stadia-SHAPED descriptor, CONSTRUCTED from public descriptions of the
// controller's HID layout. **NOT captured from a device.**
//
// PLAN.md allows this explicitly ("a Stadia-shaped one built from public
// descriptions") until CHECKPOINT 3a provides the real bytes. What it is
// faithful about is the shape that makes a Stadia awkward:
//
//   * report ID 3, not 1
//   * 16-bit axes rather than 8-bit, declared 0..65535
//   * a 4-bit hat with 4 bits of padding after it
//   * buttons spread across more than one byte, as a usage range
//   * a vendor-defined collection at the end, which the parser must skip
//
// Report 3 payload, 10 bytes:
//   bytes 0-1  X   (16 bits, 0..65535)
//   bytes 2-3  Y   (16 bits)
//   bytes 4-5  Z   (16 bits)
//   bytes 6-7  Rz  (16 bits)
//   byte 8 low hat (4 bits, 0..7), high 4 bits padding
//   byte 9     buttons 1..8
#include <cstdint>

static const uint8_t kStadiaShaped[] = {
    0x05, 0x01,              // Usage Page (Generic Desktop)
    0x09, 0x05,              // Usage (Gamepad)
    0xA1, 0x01,              // Collection (Application)
    0x85, 0x03,              //   Report ID (3)
    0x09, 0x30,              //   Usage (X)
    0x09, 0x31,              //   Usage (Y)
    0x09, 0x32,              //   Usage (Z)
    0x09, 0x35,              //   Usage (Rz)
    0x15, 0x00,              //   Logical Minimum (0)
    0x27, 0xFF, 0xFF, 0x00, 0x00,  // Logical Maximum (65535)
    0x75, 0x10,              //   Report Size (16)
    0x95, 0x04,              //   Report Count (4)
    0x81, 0x02,              //   Input (Data,Var,Abs)
    0x09, 0x39,              //   Usage (Hat switch)
    0x15, 0x00,              //   Logical Minimum (0)
    0x25, 0x07,              //   Logical Maximum (7)
    0x75, 0x04,              //   Report Size (4)
    0x95, 0x01,              //   Report Count (1)
    0x81, 0x42,              //   Input (Data,Var,Abs,Null State)
    0x75, 0x04,              //   Report Size (4)
    0x95, 0x01,              //   Report Count (1)
    0x81, 0x03,              //   Input (Const,Var,Abs) -- padding
    0x05, 0x09,              //   Usage Page (Button)
    0x19, 0x01,              //   Usage Minimum (Button 1)
    0x29, 0x08,              //   Usage Maximum (Button 8)
    0x15, 0x00,              //   Logical Minimum (0)
    0x25, 0x01,              //   Logical Maximum (1)
    0x75, 0x01,              //   Report Size (1)
    0x95, 0x08,              //   Report Count (8)
    0x81, 0x02,              //   Input (Data,Var,Abs)
    0xC0,                    // End Collection
    // A vendor collection after the gamepad, which the parser must not read
    // fields out of. Stadia pads carry one; so do most modern controllers.
    0x06, 0x00, 0xFF,        // Usage Page (Vendor Defined 0xFF00)
    0x09, 0x01,              // Usage (Vendor 1)
    0xA1, 0x01,              // Collection (Application)
    0x85, 0x05,              //   Report ID (5)
    0x09, 0x30,              //   Usage (Vendor 0x30) -- NOT Generic Desktop X
    0x15, 0x00,              //   Logical Minimum (0)
    0x26, 0xFF, 0x00,        //   Logical Maximum (255)
    0x75, 0x08,              //   Report Size (8)
    0x95, 0x04,              //   Report Count (4)
    0x81, 0x02,              //   Input (Data,Var,Abs)
    0xC0,                    // End Collection
};
