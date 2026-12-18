#include <doctest/doctest.h>

#include <string>

#include "fact_form.h"

namespace {
	gedcomx::Date bcDate() {
		gedcomx::Date d;
		d.original = "15 March 44 BC";
		d.formal = "-0044-03-15";
		d.sortValue = 1705428;
		return d;
	}
}

TEST_CASE("A date keeps its own original text when the Place box is empty") {
	const auto fact = whp::factFromForm(gedcomx::Fact{}, "http://gedcomx.org/Birth", bcDate(), "", "", "");
	CHECK(fact.date.original == "15 March 44 BC");
	CHECK(fact.date.formal == "-0044-03-15");
	REQUIRE(fact.date.sortValue.has_value());
	CHECK(*fact.date.sortValue == 1705428);
}

TEST_CASE("The Place text goes to the place and never into the date") {
	const auto fact = whp::factFromForm(gedcomx::Fact{}, "http://gedcomx.org/Birth", bcDate(), "Rome, Italy", "", "");
	CHECK(fact.place.original == "Rome, Italy");
	CHECK(fact.date.original == "15 March 44 BC");
}

TEST_CASE("A fact with no date stays without a date even when it has place text") {
	const auto fact = whp::factFromForm(gedcomx::Fact{}, "http://gedcomx.org/Residence", gedcomx::Date{}, "Rome, Italy", "", "");
	CHECK(fact.date.original.empty());
	CHECK(fact.date.formal.empty());
	CHECK(fact.place.original == "Rome, Italy");
}

TEST_CASE("The place link is stored, and an empty id clears it") {
	const auto linked = whp::factFromForm(gedcomx::Fact{}, "http://gedcomx.org/Birth", gedcomx::Date{}, "", "PL_1", "");
	CHECK(linked.place.descriptionId == "PL_1");
	const auto cleared = whp::factFromForm(linked, "http://gedcomx.org/Birth", gedcomx::Date{}, "", "", "");
	CHECK(cleared.place.descriptionId.empty());
}

TEST_CASE("Editing a fact keeps what the form does not show") {
	gedcomx::Fact base;
	base.id = "F_1";
	base.value = "farmer";
	base.conclusion.confidence = "http://gedcomx.org/High";
	base.conclusion.notes.push_back({ "en", "subject", "a note" });
	const auto fact = whp::factFromForm(base, "http://gedcomx.org/Occupation", bcDate(), "", "", "farmer");
	CHECK(fact.id == "F_1");
	CHECK(fact.value == "farmer");
	CHECK(fact.conclusion.confidence == "http://gedcomx.org/High");
	CHECK(fact.conclusion.notes.size() == 1);
	CHECK(fact.type == "http://gedcomx.org/Occupation");
}

TEST_CASE("The calendar and quality of a date pass through unchanged") {
	gedcomx::Date d;
	d.original = "10 May 5625 (Hebrew)";
	d.formal = "+5625-05-10";
	d.calendar = "Hebrew";
	d.quality = "estimated";
	const auto fact = whp::factFromForm(gedcomx::Fact{}, "http://gedcomx.org/Birth", d, "somewhere", "", "");
	CHECK(fact.date.calendar == "Hebrew");
	CHECK(fact.date.quality == "estimated");
	CHECK(fact.date.original == "10 May 5625 (Hebrew)");
}

TEST_CASE("The value from the form is stored") {
	const auto fact = whp::factFromForm(gedcomx::Fact{}, "http://gedcomx.org/Occupation", gedcomx::Date{}, "", "", "farmer");
	CHECK(fact.value == "farmer");
}

TEST_CASE("An empty value box clears the value") {
	gedcomx::Fact base;
	base.value = "farmer";
	const auto fact = whp::factFromForm(base, "http://gedcomx.org/Occupation", gedcomx::Date{}, "", "", "");
	CHECK(fact.value.empty());
}