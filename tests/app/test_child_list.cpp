#include <doctest/doctest.h>

#include "child_list.h"
#include "gedcomx/parent_child.h"

namespace {
	gedcomx::Relationship parentLink(const std::string& parent, const std::string& child, std::optional<int> order = std::nullopt) {
		gedcomx::Relationship r;
		r.type = gedcomx::kParentChildType;
		r.person1Id = parent;
		r.person2Id = child;
		r.childOrder = order;
		return r;
	}

	std::vector<std::string> ids(const std::vector<whp::ChildEntry>& list) {
		std::vector<std::string> out;
		for (const auto& e : list)
			out.push_back(e.childId);
		return out;
	}
}

TEST_CASE("Saved order beats birth date") {
	std::vector<gedcomx::Relationship> rels = { parentLink("P", "a", 2), parentLink("P", "b", 1) };
	std::map<std::string, long long> birth = { { "a", 100 },{ "b", 900 } };
	CHECK(ids(whp::childrenOf("P", rels, birth)) == std::vector<std::string>{ "b", "a" });
}

TEST_CASE("Children with no saved order come after, by birth date, unknown last, then id") {
	std::vector<gedcomx::Relationship> rels = { parentLink("P", "z"), parentLink("P", "y"), parentLink("P", "x"), parentLink("P", "w", 5) };
	std::map<std::string, long long> birth = { { "z", 100 },{ "y", 50 } };  // x has no birth date
	CHECK(ids(whp::childrenOf("P", rels, birth)) == std::vector<std::string>{ "w", "y", "z", "x" });
}

TEST_CASE("Ties fall back to the id") {
	std::vector<gedcomx::Relationship> rels = { parentLink("P", "b"), parentLink("P", "a") };
	CHECK(ids(whp::childrenOf("P", rels, {})) == std::vector<std::string>{ "a", "b" });
}

TEST_CASE("The smallest saved order over all of a child's parent links is used") {
	std::vector<gedcomx::Relationship> rels = { parentLink("P", "a", 5), parentLink("Q", "a", 1), parentLink("P", "b", 3) };
	CHECK(ids(whp::childrenOf("P", rels, {})) == std::vector<std::string>{ "a", "b" });
}

TEST_CASE("The other parent is reported, and empty for a single parent") {
	std::vector<gedcomx::Relationship> rels = { parentLink("P", "a"), parentLink("Q", "a"), parentLink("P", "b") };
	const auto list = whp::childrenOf("P", rels, {});
	REQUIRE(list.size() == 2);
	CHECK(list[0].otherParentId == "Q");
	CHECK(list[1].otherParentId.empty());
}

TEST_CASE("Only this parent's children are listed, and couple links are ignored") {
	gedcomx::Relationship couple;
	couple.type = "http://gedcomx.org/Couple";
	couple.person1Id = "P";
	couple.person2Id = "Q";
	std::vector<gedcomx::Relationship> rels = { parentLink("P", "a"), parentLink("Q", "b"), couple };
	CHECK(ids(whp::childrenOf("P", rels, {})) == std::vector<std::string>{ "a" });
}