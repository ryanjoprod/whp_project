#include <algorithm>
#include <climits>
#include <tuple>

#include "child_list.h"

#include "gedcomx/parent_child.h"

namespace whp {
	std::vector<ChildEntry> childrenOf(const std::string& parentId, const std::vector<gedcomx::Relationship>& relationships, const std::map<std::string, long long>& birthSort) {
		std::map<std::string, int> order;  // child id -> smallest saved order over all its parent links
		std::map<std::string, std::string> otherParent;  // child id -> first parent that is not parentId

		for (const auto& rel : relationships) {
			if (rel.type != gedcomx::kParentChildType) continue;
			if (rel.childOrder) {
				auto [it, inserted] = order.try_emplace(rel.person2Id, *rel.childOrder);
				if (!inserted)
					it->second = std::min(it->second, *rel.childOrder);
			}
			if (rel.person1Id != parentId)
				otherParent.try_emplace(rel.person2Id, rel.person1Id);
		}

		std::vector<ChildEntry> result;
		for (const auto& rel : relationships) {
			if (rel.type != gedcomx::kParentChildType || rel.person1Id != parentId) continue;
			ChildEntry entry;
			entry.childId = rel.person2Id;
			entry.parentage = gedcomx::parentageTypeOf(rel);
			if (auto other = otherParent.find(rel.person2Id); other != otherParent.end())
				entry.otherParentId = other->second;
			result.push_back(entry);
		}

		auto keyOf = [&](const ChildEntry& e) {
			const auto o = order.find(e.childId);
			const auto b = birthSort.find(e.childId);
			return std::make_tuple(o != order.end() ? o->second : INT_MAX,
				b != birthSort.end() ? b->second : LLONG_MAX,
				e.childId);
		};
		std::stable_sort(result.begin(), result.end(),
			[&](const ChildEntry a, const ChildEntry& b) {
				return keyOf(a) < keyOf(b);
		});
		
		return result;
	}
}