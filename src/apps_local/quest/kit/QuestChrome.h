#pragma once
// CrossNext's lib/GfxRenderer/ChromeRegion.h tracks a light or dark header band
// for its output-polarity compensation. CrossRetro has no such setting: the
// toybox header is always the black band, so the Quest's kit reads a constant
// "dark" here and records the band height for layout only.
namespace questchrome {
inline constexpr bool lightHeader = false;
inline int headerHeight = 0;
inline bool headerIsLight() { return false; }
inline void recordPaintedHeader(int height, bool) { headerHeight = height; }
}  // namespace questchrome
