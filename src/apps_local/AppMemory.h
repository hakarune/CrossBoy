#pragma once

// Large app allocations: PSRAM on boards that have it, internal RAM on boards
// that do not, with a per-device single-allocation ceiling. An X4 has no PSRAM
// and little internal heap; returning nullptr above the ceiling makes callers
// report "not enough memory" instead of fragmenting the heap or failing deep
// inside a subsystem.
//
// Free with appmem::release(), which matches the allocation route. Host builds
// use the ordinary heap and the internal-RAM ceiling, so tests exercise the
// no-PSRAM limits.

#include <cstddef>
#include <cstdint>

#if defined(ARDUINO_ARCH_ESP32) && !defined(SIMULATOR)
#include <esp_heap_caps.h>
#else
#include <cstdlib>
#endif

namespace appmem {

inline constexpr size_t kInternalLimit = 64u * 1024u;
inline constexpr size_t kPsramLimit = 16u * 1024u * 1024u;

inline bool hasPsram() {
#if defined(ARDUINO_ARCH_ESP32) && !defined(SIMULATOR)
  return heap_caps_get_total_size(MALLOC_CAP_SPIRAM) > 0;
#else
  return false;
#endif
}

inline constexpr size_t limitFor(const bool psram) { return psram ? kPsramLimit : kInternalLimit; }

inline size_t deviceLimit() { return limitFor(hasPsram()); }

inline bool withinLimit(const size_t bytes, const bool psram) { return bytes <= limitFor(psram); }

inline void* alloc(const size_t bytes) {
  if (bytes == 0) return nullptr;
  const bool psram = hasPsram();
  if (!withinLimit(bytes, psram)) return nullptr;
#if defined(ARDUINO_ARCH_ESP32) && !defined(SIMULATOR)
  const uint32_t caps = psram ? (MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT) : (MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
  return heap_caps_malloc(bytes, caps);
#else
  return std::malloc(bytes);
#endif
}

inline void* calloc(const size_t count, const size_t bytes) {
  if (count == 0 || bytes == 0 || count > SIZE_MAX / bytes) return nullptr;
  const size_t total = count * bytes;
  const bool psram = hasPsram();
  if (!withinLimit(total, psram)) return nullptr;
#if defined(ARDUINO_ARCH_ESP32) && !defined(SIMULATOR)
  const uint32_t caps = psram ? (MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT) : (MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
  return heap_caps_calloc(count, bytes, caps);
#else
  return std::calloc(count, bytes);
#endif
}

inline void release(void* pointer) {
  if (pointer == nullptr) return;
#if defined(ARDUINO_ARCH_ESP32) && !defined(SIMULATOR)
  heap_caps_free(pointer);
#else
  std::free(pointer);
#endif
}

}  // namespace appmem
