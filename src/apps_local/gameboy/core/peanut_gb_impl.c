// The single translation unit that instantiates Peanut-GB (it is a
// header-only library). The defines MUST match GameBoyActivity.h's, so both
// see one gb_s layout.
//
// Copied from Ink-boy, where the whole file sat behind `#if
// defined(CROSSINK_GAMEBOY)`, a CrossInk macro this fork never defines: the
// first device build linked with every gb_* symbol missing. The gate is gone.

#define PEANUT_GB_IS_LITTLE_ENDIAN 1
#define ENABLE_SOUND 0
#define ENABLE_LCD 1
#include <peanut_gb.h>
