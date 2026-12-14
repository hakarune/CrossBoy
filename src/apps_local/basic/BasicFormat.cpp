#include "BasicFormat.h"

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>

namespace basic {

namespace {

// Normalise x to six significant digits: mantissa digits in `mant` (no point),
// decimal exponent in `exp10`, so x == 0.mant * 10^(exp10 + len). Returns the
// trimmed mantissa length.
int normalise(const double x, char* mant, const size_t cap, int& exp10) {
  char sci[48];
  std::snprintf(sci, sizeof(sci), "%.5e", x);  // d.dddddE+-xx
  int m = 0;
  const char* p = sci;
  mant[m++] = *p++;
  if (*p == '.') {
    ++p;
    while (*p != 'e' && *p != 'E' && m < static_cast<int>(cap) - 1) mant[m++] = *p++;
  }
  mant[m] = '\0';
  while (*p != 'e' && *p != 'E' && *p != '\0') ++p;
  exp10 = (*p != '\0') ? std::atoi(p + 1) : 0;
  // Trim trailing zeros: 6 digits were a wish, not a promise (1.500000e+00).
  while (m > 1 && mant[m - 1] == '0') mant[--m] = '\0';
  return m;
}

void renderFixed(const int exp10, const char* const mant, const int mlen, char* const out, const size_t cap) {
  char tmp[64];
  if (exp10 >= 0) {
    const int intLen = exp10 + 1;
    char ipart[24];
    int i = 0;
    for (; i < intLen && i < static_cast<int>(sizeof(ipart)) - 1; ++i) {
      ipart[i] = i < mlen ? mant[i] : '0';
    }
    ipart[i] = '\0';
    if (mlen > intLen) {
      std::snprintf(tmp, sizeof(tmp), "%s.%s", ipart, mant + intLen);
    } else {
      std::snprintf(tmp, sizeof(tmp), "%s", ipart);
    }
  } else {
    // Below one: ".05", no leading zero, zeros carried from the exponent.
    char frac[40];
    const int zeros = -exp10 - 1;
    int k = 0;
    for (int i = 0; i < zeros && k < static_cast<int>(sizeof(frac)) - 1; ++i) frac[k++] = '0';
    frac[k] = '\0';
    std::snprintf(tmp, sizeof(tmp), ".%s%s", frac, mant);
  }
  std::snprintf(out, cap, "%s", tmp);
}

void renderSci(const int exp10, const char* const mant, const int mlen, char* const out, const size_t cap) {
  // MS scientific form: one digit, a point, the rest, then E with a signed
  // exponent of at least two digits ("1.23457E+08", "1E-03"); no point when
  // there is no fraction ("1E+08", not "1.E+08").
  char tmp[48];
  if (mlen > 1) {
    std::snprintf(tmp, sizeof(tmp), "%c.%sE%+03d", mant[0], mant + 1, exp10);
  } else {
    std::snprintf(tmp, sizeof(tmp), "%cE%+03d", mant[0], exp10);
  }
  std::snprintf(out, cap, "%s", tmp);
}

void render(const double v, char* const out, const size_t cap) {
  if (out == nullptr || cap == 0) return;
  out[0] = '\0';
  if (v == 0.0) {
    // -0.0 included: MS prints zero without a sign.
    std::snprintf(out, cap, " 0");
    return;
  }
  const bool neg = v < 0;
  const double x = neg ? -v : v;
  const char sign = neg ? '-' : ' ';

  // Whole numbers below ten million print as plain digits, at the exact
  // precision a double holds (fp integers below 2^53 are exact).
  if (x < 1e7 && x == std::floor(x)) {
    char digits[40];
    std::snprintf(digits, sizeof(digits), "%.0f", x);
    std::snprintf(out, cap, "%c%s", sign, digits);
    return;
  }

  char mant[24];
  int exp10 = 0;
  const int mlen = normalise(x, mant, sizeof(mant), exp10);
  char body[64];
  // Fixed while 0.01 <= |x| < ten million, scientific outside.
  if (exp10 >= -2 && exp10 <= 6) {
    renderFixed(exp10, mant, mlen, body, sizeof(body));
  } else {
    renderSci(exp10, mant, mlen, body, sizeof(body));
  }
  std::snprintf(out, cap, "%c%s", sign, body);
}

}  // namespace

void formatNumber(const double v, char* const out, const size_t cap) { render(v, out, cap); }

void formatNumberBare(const double v, char* const out, const size_t cap) {
  char with[64];
  render(v, with, sizeof(with));
  const char* p = with;
  if (*p == ' ' || *p == '-') ++p;  // bare callers want the digits, not the sign column
  std::snprintf(out, cap, "%s", p);
}

}  // namespace basic
