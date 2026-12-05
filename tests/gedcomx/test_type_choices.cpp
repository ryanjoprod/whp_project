#include <doctest/doctest.h>

#include <string>
#include <vector>
#include <set>

#include "gedcomx/type_choices.h"

using gedcomx::makeTypeChoices;
using gedcomx::indexOfType;
using gedcomx::trimType;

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
	CHECK(gedcomx::findBuiltIn(builtIns, "birth") == "http://gedcomx.org/Birth");
	CHECK(gedcomx::findBuiltIn(builtIns, "DEATH") == "http://gedcomx.org/Death");
	CHECK(gedcomx::findBuiltIn(builtIns, "http://gedcomx.org/Birth") == "http://gedcomx.org/Birth");
}

TEST_CASE("findBuiltIn returns nothin for a new type or blank text") {
	const std::vector<std::string> builtIns = { "http://gedcomx.org/Birth" };
	CHECK(gedcomx::findBuiltIn(builtIns, "Pilgrimage") == "");
	CHECK(gedcomx::findBuiltIn(builtIns, "") == "");
}

TEST_CASE("A custom that matches a built-in's short form is droppedfrom the choices") {
	const auto c = gedcomx::makeTypeChoices({ "http://gedcomx.org/Birth" }, { "Birth", "Pilgrimage" });
	const std::vector<std::string> expected = { "http://gedcomx.org/Birth", "Pilgrimage" };
	CHECK(c.values == expected);
}

TEST_CASE("Category labels are readable, and an unknown category is shown as it is") {
	CHECK(gedcomx::customTypeCategoryLabel("person_fact") == "Person facts");
	CHECK(gedcomx::customTypeCategoryLabel("relationship_fact") == "Relationship facts");
	CHECK(gedcomx::customTypeCategoryLabel("event") == "Events");
	CHECK(gedcomx::customTypeCategoryLabel("event_role") == "Event roles");
	CHECK(gedcomx::customTypeCategoryLabel("place") == "Places");
	CHECK(gedcomx::customTypeCategoryLabel("mystery") == "mystery");
}

TEST_CASE("Every listed category has a label of its own") {
	for (const auto& c : gedcomx::customTypeCategories())
		CHECK(gedcomx::customTypeCategoryLabel(c) != c);
}

TEST_CASE("The categories are listed without repeats") {
	const auto& cats = gedcomx::customTypeCategories();
	const std::set<std::string> unique(cats.begin(), cats.end());
	CHECK(unique.size() == cats.size());
}