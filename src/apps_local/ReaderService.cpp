#include "ReaderService.h"

#include <HalStorage.h>

namespace reader_service {

std::string prefix() {
  HalFile file;
  if (!Storage.openFileForRead("READSVC", kPath, file)) return {};
  char buf[200] = {};
  const int n = file.read(reinterpret_cast<uint8_t*>(buf), sizeof(buf) - 1);
  file.close();
  std::string out(buf, n > 0 ? static_cast<size_t>(n) : 0);
  if (out.rfind("\xEF\xBB\xBF", 0) == 0) out.erase(0, 3);
  const size_t eol = out.find_first_of("\r\n");
  if (eol != std::string::npos) out.resize(eol);
  while (!out.empty() && (out.back() == ' ' || out.back() == '\t')) out.pop_back();
  size_t lead = 0;
  while (lead < out.size() && (out[lead] == ' ' || out[lead] == '\t')) ++lead;
  out.erase(0, lead);
  // Only a web address counts; anything else (a stray note) means "none".
  if (out.rfind("http://", 0) != 0 && out.rfind("https://", 0) != 0) return {};
  return out;
}

}  // namespace reader_service
