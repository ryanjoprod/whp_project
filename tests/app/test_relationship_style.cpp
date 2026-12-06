#include <doctest/doctest.h>

#include <initializer_list>
#include <string>
#include <vector>

#include "relationship_style.h"
#include "gedcomx/parent_child.h"

using whp::LineColor;
using whp::LinePattern;

namespace {
	static gedcomx::Relationship makeRel(const std::string& type, std::initializer_list<const char*> factTypes = {}) {
		gedcomx::Relationship r;
		r.type = type;
		for (const char* t : factTypes) {
			gedcomx::Fact f;
			f.type = t;
			r.facts.push_back(f);
		}
		return r;
	}

	gedcomx::Relationship makeCouple(std::initializer_list<const char*> factTypes = {}) {
		return makeRel("http://gedcomx.org/Couple", factTypes);
	}

	gedcomx::Relationship makeParentChild(std::initializer_list<const char*> factTypes = {}) {
		return makeRel(gedcomx::kParentChildType, factTypes);
	}

	std::vector<std::string> labelsOf(const std::vector<whp::LegendEntry>& entries) {
		std::vector<std::string> labels;
		for (const auto& e : entries)
			labels.push_back(e.label);
		return labels;
	}
}

TEST_CASE("A parent-child link with no parentage is a solid amber line") {
	const auto s = whp::relationshipStyleFor(makeParentChild());
	CHECK(s.pattern == LinePattern::Solid);
	CHECK(s.color == LineColor::ParentChild);
}

TEST_CASE("A biological parent link is solid amber") {
	const auto s = whp::relationshipStyleFor(makeParentChild({ gedcomx::kBiologicalParent }));
	CHECK(s.pattern == LinePattern::Solid);
	CHECK(s.color == LineColor::ParentChild);
}

TEST_CASE("Each other parentage type has its own pattern") {
	CHECK(whp::relationshipStyleFor(makeParentChild({ gedcomx::kAdoptiveParent })).pattern == LinePattern::Dashed);
	CHECK(whp::relationshipStyleFor(makeParentChild({ gedcomx::kStepParent })).pattern == LinePattern::Dotted);
	CHECK(whp::relationshipStyleFor(makeParentChild({ gedcomx::kFosterParent })).pattern == LinePattern::DashDot);
	CHECK(whp::relationshipStyleFor(makeParentChild({ gedcomx::kAdoptiveParent })).color == LineColor::ParentChild);
}

TEST_CASE("A guardian link is long-dashed in the lighter amber") {
	const auto s = whp::relationshipStyleFor(makeParentChild({ gedcomx::kGuardianParent }));
	CHECK(s.pattern == LinePattern::LongDashed);
	CHECK(s.color == LineColor::ParentChildLight);
}

TEST_CASE("A couple with no facts is a solid gray line") {
	const auto s = whp::relationshipStyleFor(makeCouple());
	CHECK(s.pattern == LinePattern::Solid);
	CHECK(s.color == LineColor::Couple);
}

TEST_CASE("Marriage and civil union are solid") {
	CHECK(whp::relationshipStyleFor(makeCouple({ "http://gedcomx.org/Marriage" })).pattern == LinePattern::Solid);
	CHECK(whp::relationshipStyleFor(makeCouple({ "http://gedcomx.org/CivilUnion" })).pattern == LinePattern::Solid);
}

TEST_CASE("Common-law marriage and dometic partnership are dashed gray") {
	const auto a = whp::relationshipStyleFor(makeCouple({ "http://gedcomx.org/CommonLawMarriage" }));
	const auto b = whp::relationshipStyleFor(makeCouple({ "http://gedcomx.org/DomesticPartnership" }));
	CHECK(a.pattern == LinePattern::Dashed);
	CHECK(a.color == LineColor::Couple);
	CHECK(b.pattern == LinePattern::Dashed);
	CHECK(b.color == LineColor::Couple);
}

TEST_CASE("Divorce, annulment and separation are dotted red") {
	for (const char* type : { "http://gedcomx.org/Divorce", "http://gedcomx.org/Annulment", "http://gedcomx.org/Separation" }) {
		const auto s = whp::relationshipStyleFor(makeCouple({ type }));
		CHECK(s.pattern == LinePattern::Dotted);
		CHECK(s.color == LineColor::CoupleEnded);
	}
}

TEST_CASE("An ended couple wins over a marriage, and marriage wins over common-law") {
	const auto ended = whp::relationshipStyleFor(makeCouple({ "http://gedcomx.org/Marriage", "http://gedcomx.org/Divorce" }));
	CHECK(ended.pattern == LinePattern::Dotted);
	CHECK(ended.color == LineColor::CoupleEnded);

	const auto married = whp::relationshipStyleFor(makeCouple({ "http://gedcomx.org/CommonLawMarriage", "http://gedcomx.org/Marriage" }));
	CHECK(married.pattern == LinePattern::Solid);
	CHECK(married.color == LineColor::Couple);
}

TEST_CASE("A custom fact type or an unknown relationship type keeps the default look") {
	const auto customFact = whp::relationshipStyleFor(makeCouple({ "Handfasting" }));
	CHECK(customFact.pattern == LinePattern::Solid);
	CHECK(customFact.color == LineColor::Couple);

	const auto unknown = whp::relationshipStyleFor(makeRel("http://example.org/Mentor"));
	CHECK(unknown.pattern == LinePattern::Solid);
	CHECK(unknown.color == LineColor::Couple);
}

TEST_CASE("The legend is empty when there are no relationship") {
	CHECK(whp::legendFor({}).empty());
}

TEST_CASE("The legend lists each style once, in table order") {
	const std::vector<gedcomx::Relationship> rels = {
		makeCouple({ "http://gedcomx.org/Divorce" }),
		makeParentChild({ gedcomx::kAdoptiveParent }),
		makeParentChild({ gedcomx::kAdoptiveParent }),
		makeParentChild(),
	};
	const std::vector<std::string> expected = { "Parent", "Adoptive parent", "Ended couple" };
	CHECK(labelsOf(whp::legendFor(rels)) == expected);
}