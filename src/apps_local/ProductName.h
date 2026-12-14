#pragma once

// The firmware's own name, as the boot and sleep screens print it under the
// logo. A fork constant rather than a translation: upstream's STR_CROSSPLAY
// says "CrossPlay" in some forty language files, and a product name is not
// translated anyway. Changing it here changes it everywhere it is drawn.
namespace crossretro {
inline constexpr const char* kProductName = "CrossRetro";
}  // namespace crossretro
