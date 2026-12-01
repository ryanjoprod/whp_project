#include <doctest/doctest.h>

#include "gedcomx/parser.h"
#include "gedcomx/date_parts.h"

namespace {
    gedcomx::Fact birthFactWithDate(const std::string& dateJson) {
        return gedcomx::parseFact(nlohmann::json::parse(
            R"({"id":"F1","type":"http://gedcomx.org/Birth","date":)" + dateJson + "}"
        ));
    }
}

TEST_CASE("parsePerson extracts id and primary name") {
	auto j = nlohmann::json::parse(R"({
        "id": "P1",
        "names": [
            {
                "nameForms": [
                    {
                        "fullText": "George Washington",
                        "parts": [
                            { "value": "George", "type": "http://gedcomx.org/Given" },
                            { "value": "Washington", "type": "http://gedcomx.org/Surname" }
                        ]
                    }
                ]
            }
        ]
    })");

	gedcomx::Person person = gedcomx::parsePerson(j);

	CHECK(person.id == "P1");
	CHECK(person.primaryFullText() == "George Washington");
	REQUIRE(person.names.size() == 1);
	REQUIRE(person.names[0].nameForms.size() == 1);
	REQUIRE(person.names[0].nameForms[0].parts.size() == 2);
	CHECK(person.names[0].nameForms[0].parts[0].value == "George");
	CHECK(person.names[0].nameForms[0].parts[0].type == "http://gedcomx.org/Given");
}

TEST_CASE("parsePerson handles missing optional fields gracefully") {
	nlohmann::json j = { {"id", "P2"} };  // no names, no facts, no conclusion fields

	gedcomx::Person person = gedcomx::parsePerson(j);

	CHECK(person.id == "P2");
	CHECK(person.primaryFullText() == "");
	CHECK(person.names.empty());
	CHECK(person.facts.empty());
	CHECK(person.conclusion.confidence == "");
}

TEST_CASE("parsePersons reads multiple persons from a document") {
    auto doc = nlohmann::json::parse("{\"persons\":[{\"id\":\"P1\"},{\"id\":\"P2\"}]}");

    auto people = gedcomx::parsePersons(doc);

    REQUIRE(people.size() == 2);
    CHECK(people[0].id == "P1");
    CHECK(people[1].id == "P2");
}

TEST_CASE("A formal date from a file gets its sort value worked out") {
    auto fact = birthFactWithDate(R"({"original":"20 January 1878","formal":"+1878-01-20"})");
    REQUIRE(fact.date.sortValue.has_value());
    CHECK(*fact.date.sortValue == *gedcomx::julianDayNumber({ 1878, 1, 20 }, ""));
    CHECK(fact.date.original == "20 January 1878");  // the file's own words are kept
}

TEST_CASE("A range from a file sorts by its start") {
    auto fact = birthFactWithDate(R"({"original":"Feb to May 1825","formal":"+1825-02/+1825-05"})");
    REQUIRE(fact.date.sortValue.has_value());
    CHECK(*fact.date.sortValue == *gedcomx::julianDayNumber({ 1825, 2, 0 }, ""));
}

TEST_CASE("A sort value in the file wins over the formal date") {
    auto fact = birthFactWithDate(R"({"original":"x","formal":"+1878-01-20","sortValue":5})");
    REQUIRE(fact.date.sortValue.has_value());
    CHECK(*fact.date.sortValue == 5);
} 

TEST_CASE("A formal date that cannot be read gets no sort value") {
    auto fact = birthFactWithDate(R"({"original":"sometime","formal":"not a date"})");
    CHECK_FALSE(fact.date.sortValue.has_value());
}