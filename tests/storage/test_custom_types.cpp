#include <doctest/doctest.h>

#include <filesystem>
#include <string>
#include <vector>

#include "storage/database.h"

namespace fs = std::filesystem;

namespace {
	std::vector<std::string> valuesIn(const std::vector<storage::CustomType>& all, const std::string& category) {
		std::vector<std::string> out;
		for (const auto& t : all)
			if (t.category == category) out.push_back(t.value);
		return out;
	}
}

TEST_CASE("A saved custom type comes back from the list") {
	storage::Database db(":memory:");
	db.saveCustomType("person_fact", "Baptism of Fire");

	const auto all = db.loadCustomTypes();
	REQUIRE(all.size() == 1);
	CHECK(all[0].category == "person_fact");
	CHECK(all[0].value == "Baptism of Fire");
}

TEST_CASE("Saving the same custom type twice keeps one row") {
	storage::Database db(":memory:");
	db.saveCustomType("event", "Guild Admission");
	db.saveCustomType("event", "Guild Admission");

	CHECK(db.loadCustomTypes().size() == 1);
}

TEST_CASE("The same value can exist in two categories") {
	storage::Database db(":memory:");
	db.saveCustomType("event", "Pilgrimage");
	db.saveCustomType("person_fact", "Pilgrimage");

	const auto all = db.loadCustomTypes();
	CHECK(valuesIn(all, "event") == std::vector<std::string>{ "Pilgrimage" });
	CHECK(valuesIn(all, "person_fact") == std::vector<std::string>{ "Pilgrimage" });
}

TEST_CASE("A blank category or value saves nothing") {
	storage::Database db(":memory:");
	db.saveCustomType("event", "");
	db.saveCustomType("", "Pilgrimage");

	CHECK(db.loadCustomTypes().empty());
}

TEST_CASE("Custom types come back ordered by category, then value ignoring case") {
	storage::Database db(":memory:");
	db.saveCustomType("place", "Hamlet");
	db.saveCustomType("event", "zeta");
	db.saveCustomType("event", "Alpha");
	db.saveCustomType("event", "beta");

	const auto all = db.loadCustomTypes();
	CHECK(valuesIn(all, "event") == std::vector<std::string>{ "Alpha", "beta", "zeta" });
	REQUIRE(all.size() == 4);
	CHECK(all[0].category == "event");  // "event" sorts  before "place"
	CHECK(all[3].category == "place");
}

TEST_CASE("Deleting removes only the matching category and value") {
	storage::Database db(":memory:");
	db.saveCustomType("event", "Pilgrimage");
	db.saveCustomType("event", "Guild Admission");
	db.saveCustomType("person_fact", "Pilgrimage");

	db.deleteCustomType("event", "Pilgrimage");

	const auto all = db.loadCustomTypes();
	CHECK(valuesIn(all, "event") == std::vector<std::string>{ "Guild Admission" });
	CHECK(valuesIn(all, "person_fact") == std::vector<std::string>{ "Pilgrimage" });
}

TEST_CASE("Deleting a type that is not there does nothing") {
	storage::Database db(":memory:");
	db.saveCustomType("event", "Pilgrimage");

	CHECK_NOTHROW(db.deleteCustomType("event", "Nope"));
	CHECK(db.loadCustomTypes().size() == 1);
}

TEST_CASE("Custom types survive closing and reopening the project") {
	const fs::path path = fs::temp_directory_path() / "whp_custom_types_reopen.db";
	fs::remove(path);

	{
		storage::Database db(path.string());
		db.saveCustomType("place", "Hamlet");
	}  // closed here

	{
		storage::Database reopened(path.string());
		const auto all = reopened.loadCustomTypes();
		REQUIRE(all.size() == 1);
		CHECK(all[0].value == "Hamlet");
	}

	fs::remove(path);
}