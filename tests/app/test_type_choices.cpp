#include <doctest/doctest.h>

#include <string>
#include <vector>
#include <set>

#include "type_choices.h"

using whp::makeTypeChoices;
using whp::indexOfType;
using whp::trimType;

TEST_CASE("Choices list the built-ins, then the customs") {
	const auto c = makeTypeChoices({ "Birth", "Death" }, { "Pilgrimage" });
	const std::vector<std::string> expected = { "Birth", "Death", "Pilgrimage" };
	CHECK(c.values == expected);
	CHECK(c.customEntryIndex() == 3);
	CHECK(c.count() == 4);
}

TEST_CASE("A Custom that repeated a built-in or another custom is dropped, ignoring case") {
	const auto c = makeTypeChoices({ "Birth" }, { "birth", "Pilgrimage", "PILGRIMAGE" });
	const std::vector<std::string> expected = { "Birth", "Pilgrimage" };
	CHECK(c.values == expected);
}

TEST_CASE("No custom gives just the built-ins") {
	const auto c = makeTypeChoices({ "Birth" }, {});
	CHECK(c.values.size() == 1);
	CHECK(c.customEntryIndex() == 1);
}

TEST_CASE("A stored type is found by exact text") {
	const auto c = makeTypeChoices({ "Birth", "Death" }, { "Pilgrimage" });
	CHECK(indexOfType(c, "Birth") == 0);
	CHECK(indexOfType(c, "Pilgrimage") == 2);
}

TEST_CASE("An unknown or empty stored type selects the Custom entry") {
	const auto c = makeTypeChoices({ "Birth" }, { "Pilgrimage" });
	CHECK(indexOfType(c, "Guild Admission") == c.customEntryIndex());
	CHECK(indexOfType(c, "") == c.customEntryIndex());
	CHECK(indexOfType(c, "pilgrimage") == c.customEntryIndex());  // exact match only
}

TEST_CASE("trimType strips outer whitespace and keeps inner spaces") {
	CHECK(trimType("  Guild Admission \t") == "Guild Admission");
	CHECK(trimType("   ") == "");
	CHECK(trimType("") == "");
}

TEST_CASE("findBuiltIn matches the short form and the full value, ignoring case") {
	const std::vector<std::string> builtIns = { "http://gedcomx.org/Birth", "http://gedcomx.org/Death" };
	CHECK(whp::findBuiltIn(builtIns, "birth") == "http://gedcomx.org/Birth");
	CHECK(whp::findBuiltIn(builtIns, "DEATH") == "http://gedcomx.org/Death");
	CHECK(whp::findBuiltIn(builtIns, "http://gedcomx.org/Birth") == "http://gedcomx.org/Birth");
}

TEST_CASE("findBuiltIn returns nothin for a new type or blank text") {
	const std::vector<std::string> builtIns = { "http://gedcomx.org/Birth" };
	CHECK(whp::findBuiltIn(builtIns, "Pilgrimage") == "");
	CHECK(whp::findBuiltIn(builtIns, "") == "");
}

TEST_CASE("A custom that matches a built-in's short form is droppedfrom the choices") {
	const auto c = whp::makeTypeChoices({ "http://gedcomx.org/Birth" }, { "Birth", "Pilgrimage" });
	const std::vector<std::string> expected = { "http://gedcomx.org/Birth", "Pilgrimage" };
	CHECK(c.values == expected);
}

TEST_CASE("Category labels are readable, and an unknown category is shown as it is") {
	CHECK(whp::customTypeCategoryLabel("person_fact") == "Person facts");
	CHECK(whp::customTypeCategoryLabel("relationship_fact") == "Relationship facts");
	CHECK(whp::customTypeCategoryLabel("event") == "Events");
	CHECK(whp::customTypeCategoryLabel("event_role") == "Event roles");
	CHECK(whp::customTypeCategoryLabel("place") == "Places");
	CHECK(whp::customTypeCategoryLabel("mystery") == "mystery");
}

TEST_CASE("Every listed category has a label of its own") {
	for (const auto& c : whp::customTypeCategories())
		CHECK(whp::customTypeCategoryLabel(c) != c);
}

TEST_CASE("The categories are listed without repeats") {
	const auto& cats = whp::customTypeCategories();
	const std::set<std::string> unique(cats.begin(), cats.end());
	CHECK(unique.size() == cats.size());
}

TEST_CASE("typeLabels drops the GEDCOM X prefix") {
	const auto c = whp::makeTypeChoices({ "http://gedcomx.org/Birth" }, { "Pilgrimage" });
	CHECK(whp::typeLabels(c) == std::vector<std::string>{ "Birth", "Pilgrimage" });
}

TEST_CASE("typeFromText turns the box back into the stored value") {
	const std::vector<std::string> builtIns = { "http://gedcomx.org/Birth" };
	CHECK(whp::typeFromText(builtIns, " birth ", "") == "http://gedcomx.org/Birth");
	CHECK(whp::typeFromText(builtIns, "Pilgrimage", "") == "Pilgrimage");
	CHECK(whp::typeFromText(builtIns, " ", "") == "");
}

TEST_CASE("typeFromText keeps an imported type that was not changed") {
	const std::vector<std::string> builtIns = { "http://gedcomx.org/Birth" };
	CHECK(whp::typeFromText(builtIns, "Ordination", "http://gedcomx.org/Ordination") == "http://gedcomx.org/Ordination");
}
