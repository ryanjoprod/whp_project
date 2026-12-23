#pragma once

#include <functional>
#include <optional>
#include <string>
#include <vector>

#include "gedcomx/parent_child.h"

namespace whp {
  using gedcomx::Relationship;

	// One staged child, as the editor sees it. All ids are LOCAL (no "S1:" prefix).
	struct ChildLinkInput {
		struct ParentSlot {
			bool isParent = false;  // false = "Not a parent"
			std::string parentageType;  // "" = unspecified (no fact stored)
			std::optional<Relationship> existingLink;  // as loaded from the database, if there is one
		};
		std::string childId;
		int order = 0;  // 1-based position in the editor's list; 0 = leave the stored order alone
		ParentSlot parent[2];  // [0] = Person 1, [1] = Person 2
	};

	struct ChildLinkPlan {
		std::vector<Relationship> save;  // new or changed ParentChild links, local ids
		std::vector<std::string> deleteIds;  // local ids of links to delete
	};

	ChildLinkPlan planChildLinks(const std::string& parent1Id,
		const std::string& parent2Id,
		const std::vector<ChildLinkInput>& children,
		const std::vector<Relationship>& removedLinks,
		const std::function<std::string()>& newId);
}
