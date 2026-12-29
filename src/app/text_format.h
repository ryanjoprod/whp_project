#pragma once

#include <cstddef>
#include <string>
#include <vector>

#include "gedcomx/agent.h"

namespace whp {
// Joins the parts that are not empty ("" parts are skipped, so no stray
// separators).
std::string joinNonEmpty(const std::vector<std::string> &parts,
                         const char *separator);
// "12 Main St, Ur, Dhi Qar 12345, Iraq": street,, city, "state postal",
// country; empty parts are left out.
std::string addressSummary(const gedcomx::Address &address);

// Copies src into a fixed char buffer (for ImGui text fields). Always
// null-terminates and never cuts a UTF-8 character in half. Replaces MSVC's
// strncpy_s, which is not portable.
void copyToBuffer(char *dst, std::size_t size, const char *src);

std::string lowercase(std::string s);

template <std::size_t N> void copyToBuffer(char (&dst)[N], const char *src) {
  copyToBuffer(dst, N, src);
}
} // namespace whp
