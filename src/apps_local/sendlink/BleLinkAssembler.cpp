#include "BleLinkReceiver.h"

namespace blelink {

bool Assembler::feed(const char* data, const size_t len) {
  bool completed = false;
  for (size_t i = 0; i < len; ++i) {
    const char c = data[i];
    if (c != '\n') {
      if (partial_.size() >= kMaxLinkBytes) {
        overflow_ = true;
      } else {
        partial_ += c;
      }
      continue;
    }
    std::string line;
    line.swap(partial_);
    const bool dropped = overflow_;
    overflow_ = false;
    while (!line.empty() && (line.back() == '\r' || line.back() == ' ' || line.back() == '\t')) line.pop_back();
    size_t lead = 0;
    while (lead < line.size() && (line[lead] == ' ' || line[lead] == '\t')) ++lead;
    line.erase(0, lead);
    if (dropped) continue;
    if (line.rfind("http://", 0) != 0 && line.rfind("https://", 0) != 0) continue;
    bool clean = true;
    for (const char ch : line) clean = clean && static_cast<unsigned char>(ch) > 0x20 && ch != 0x7F;
    if (!clean) continue;
    link_ = std::move(line);
    completed = true;
  }
  return completed;
}

}  // namespace blelink
