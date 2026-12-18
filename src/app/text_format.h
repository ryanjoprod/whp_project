#pragma once

#include <string>
#include <vector>

#include "gedcomx/agent.h"

namespace whp {
	// Joins the parts that are not empty ("" parts are skipped, so no stray separators).
	std::string joinNonEmpty(const std::vector<std::string>& parts, const char* separator);
	// "12 Main St, Ur, Dhi Qar 12345, Iraq": street,, city, "state postal", country; empty parts are left out.
	std::string addressSummary(const gedcomx::Address& address);
}