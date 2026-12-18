#pragma once

#include <map>
#include <string>
#include <vector>

#include "gedcomx/relationship.h"

namespace whp {
	struct ChildEntry {
		std::string childId;
		std::string otherParentId;  // empty = no other parent among these relationships
		std::string parentage;  // parentage type URI of THIS parent's link, empty = none
	};

	// The children of parentId in tree order: saved child order (smallest over all of the child's parent links),
	// then birth sort value (unknown last), then id. birthSort maps person id -> birth sort value.
	std::vector<ChildEntry> childrenOf(const std::string& parentId, const std::vector<gedcomx::Relationship>& relationships, const std::map<std::string, long long>& birthSort);
}