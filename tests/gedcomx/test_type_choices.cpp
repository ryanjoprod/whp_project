#include <doctest/doctest.h>

#include <string>
#include <vector>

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