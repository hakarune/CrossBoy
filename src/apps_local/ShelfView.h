#pragma once

// The pure half of /.crosspoint/shelf-view.cfg, which remembers whether a
// folder is showing its icon grid or its list. Freestanding so host tests can
// reach it. One line per folder that was switched, "<title> grid" or
// "<title> list"; anything else is ignored, so a junk file changes nothing.
// Keyed by the folder's title, like shelf-hidden.cfg, so it survives the
// folder table being reordered.

#include <cstddef>
#include <cstring>

namespace shelf {

// -1 when `text` holds no choice for `title`, else 0 (list) or 1 (grid). The
// last matching line wins.
inline int parseView(const char* text, const char* title) {
  if (text == nullptr || title == nullptr || title[0] == '\0') return -1;
  const size_t titleLen = std::strlen(title);
  int found = -1;
  const char* line = text;
  while (*line != '\0') {
    const char* end = line;
    while (*end != '\0' && *end != '\n') ++end;
    size_t len = static_cast<size_t>(end - line);
    if (len > 0 && line[len - 1] == '\r') --len;
    // "<title> grid" or "<title> list": the title, one space, the word.
    if (len == titleLen + 5 && std::strncmp(line, title, titleLen) == 0 && line[titleLen] == ' ') {
      const char* word = line + titleLen + 1;
      if (std::strncmp(word, "grid", 4) == 0) found = 1;
      if (std::strncmp(word, "list", 4) == 0) found = 0;
    }
    line = *end == '\0' ? end : end + 1;
  }
  return found;
}

}  // namespace shelf
