#include "gedcomx/parent_child.h"

#include <algorithm>

namespace gedcomx {
	std::string parentageTypeOf(const Relationship& link) {
		for (const auto& f : link.facts)
			if (isParentageType(f.type)) return f.type;

		return "";
	}

	bool isParentageType(const std::string& type) {
		return std::any_of(kParentageTypes.begin(), kParentageTypes.end(),
			[&](const char* t) {
				return type == t;
			});
	}
}
