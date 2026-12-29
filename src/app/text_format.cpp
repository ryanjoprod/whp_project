#include <cctype>
#include <cstring>

#include "text_format.h"

std::string whp::joinNonEmpty(const std::vector<std::string> &parts,
                              const char *separator) {
  std::string result;
  for (const auto &part : parts) {
    if (part.empty())
      continue;
    if (!result.empty())
      result += separator;
    result += part;
  }
  return result;
}

std::string whp::addressSummary(const gedcomx::Address &a) {
  return joinNonEmpty({a.street, a.city,
                       joinNonEmpty({a.stateOrProvince, a.postalCode}, " "),
                       a.country},
                      ", ");
}

void whp::copyToBuffer(char *dst, std::size_t size, const char *src) {
  if (!dst || size == 0)
    return;
  std::size_t n = src ? std::strlen(src) : 0;
  if (n >= size) {
    n = size - 1;
    // if the first byte that did not fit is a continuous byte (10xxxxxx), back
    // up to the character start
    while (n > 0 && (static_cast<unsigned char>(src[n]) & 0xC0) == 0x80)
      --n;
  }
  std::memcpy(dst, src, n);
  dst[n] = '\0';
}

std::string whp::lowercase(std::string s) {
  for (char &c : s)
    c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));

  return s;
}
