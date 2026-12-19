#include <doctest/doctest.h>

#include "test_helpers.h"
#include "storage/database.h"
#include "gedcomx/date_parts.h"
#include "gedcomx/hebrew_calendar.h"
#include "gedcomx/person.h"

namespace {
	void savePersonWithDate(storage::Database& db, const gedcomx::Date& date) {
		gedcomx::Person person;
		person.id = "P1";
		gedcomx::Fact fact;
		fact.id = "F1";
		fact.type = "http://gedcomx.org/Birth";
		fact.date = date;
		person.facts.push_back(fact);
		db.save(person, "S1");
	}

	gedcomx::Date hebrewYear() {  // a row saved before Hebrew dates has a sort value
		gedcomx::Date d;
		d.original = "AM 5785 (Hebrew)";
		d.formal = "+5785";
		d.calendar = "Hebrew";
		return d;
	}

	std::optional<long long> storedSortValue(storage::Database& db) {
		auto loaded = db.loadPerson("S1:P1");
		REQUIRE(loaded.has_value());
		REQUIRE(loaded->facts.size() == 1);
		return loaded->facts[0].date.sortValue;
	}
}

TEST_CASE("fillMissingSortValues gives a stored Hebrew date its sort value") {
	storage::Database db(":memory:");
	testutil::saveSource(db, "S1");
	savePersonWithDate(db, hebrewYear());

	CHECK(db.fillMissingSortValues() == 1);

	const auto value = storedSortValue(db);
	REQUIRE(value.has_value());
	CHECK(*value == *gedcomx::hebrewToJdn(5785, 1, 1));
	CHECK(db.loadPerson("S1:P1")->facts[0].date.original == "AM 5785 (Hebrew)");  // only the sort value changes
}

TEST_CASE("fillMissingSortValues also fills a Gregorian date") {
	storage::Database db(":memory:");
	testutil::saveSource(db, "S1");
	gedcomx::Date d;
	d.original = "5 May 1900";
	d.formal = "+1900-05-05";
	savePersonWithDate(db, d);

	CHECK(db.fillMissingSortValues() == 1);

	const auto value = storedSortValue(db);
	REQUIRE(value.has_value());
	CHECK(*value == *gedcomx::julianDayNumber({ 1900, 5, 5 }, ""));
}

TEST_CASE("fillMissingSortValues keeps a sort value that is already there") {
	storage::Database db(":memory:");
	testutil::saveSource(db, "S1");
	gedcomx::Date d = hebrewYear();
	d.sortValue = 12345;
	savePersonWithDate(db, d);

	CHECK(db.fillMissingSortValues() == 0);

	const auto value = storedSortValue(db);
	REQUIRE(value.has_value());
	CHECK(*value == 12345);
}

TEST_CASE("fillMissingSortValues leaves dates it cannot read without a value") {
	storage::Database db(":memory:");
	testutil::saveSource(db, "S1");
	gedcomx::Date d;
	d.original = "for five years";
	d.formal = "P5Y";
	savePersonWithDate(db, d);

	CHECK(db.fillMissingSortValues() == 0);
	CHECK_FALSE(storedSortValue(db).has_value());
}

TEST_CASE("fillMissingSortValues is safe to run twice") {
	storage::Database db(":memory:");
	testutil::saveSource(db, "S1");
	savePersonWithDate(db, hebrewYear());

	CHECK(db.fillMissingSortValues() == 1);
	CHECK(db.fillMissingSortValues() == 0);
}