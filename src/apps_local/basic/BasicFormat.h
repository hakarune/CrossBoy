#pragma once

#include <cstddef>

namespace basic {

// MS BASIC's PRINT number format, which type-in programs from the 1970s and
// 1980s were written against, so the terminal has to reproduce it:
//
//   - a leading space for non-negative values, '-' for negative ones;
//   - whole numbers below ten million as plain digits, no decimal point;
//   - everything else to six significant digits, in fixed notation while
//     0.01 <= |x| < ten million, scientific ("1.23457E+08") outside that;
//   - no leading zero before the point (0.5 prints as " .5");
//   - trailing zeros and a trailing point trimmed.
//
// Examples: 1 -> " 1", -1.5 -> "-1.5", 1/3 -> " .333333", 12345678 -> " 1.23457E+07",
// 0.005 -> " 5E-03".
void formatNumber(double v, char* out, size_t cap);

// The same body without the leading sign character, for STR$, which in MS
// BASIC keeps the space (STR$(1) is " 1") -- callers use formatNumber directly
// for that. This one is for the picker and error lines, which want the bare
// digits.
void formatNumberBare(double v, char* out, size_t cap);

}  // namespace basic
