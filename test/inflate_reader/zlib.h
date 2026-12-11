// zlib.h for hosts with no system zlib: the vendored miniz (compiled WITHOUT
// MINIZ_NO_ZLIB_COMPATIBLE_NAMES) provides the deflate API this test uses,
// under the same names. The device never links real zlib either -- it inflates
// with uzlib and compresses, if at all, with miniz.
#pragma once
#include "miniz.h"
