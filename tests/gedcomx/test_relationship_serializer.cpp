#include <doctest/doctest.h>

#include <string>

#include "gedcomx/parser.h"

TEST_CASE("Relationship round-trips through serliaze/parse") {
    auto original = nlohmann::json::parse(
        "{\"id\":\"R1\",\"type\":\"http://gedcomx.org/Couple\","
        "\"person1\":{\"resource\":\"#P1\"},\"person2\":{\"resource\":\"#P2\"}}");

    gedcomx::Relationship rel = gedcomx::parseRelationship(original);
    nlohmann::json serialized = gedcomx::serializeRelationship(rel);
    gedcomx::Relationship reparsed = gedcomx::parseRelationship(serialized);

    CHECK(reparsed.id == rel.id);
    CHECK(reparsed.type == rel.type);
    CHECK(reparsed.person1Id == rel.person1Id);
    CHECK(reparsed.person2Id == rel.person2Id);
    CHECK(reparsed.person2Id == rel.person2Id);
}

TEST_CASE("A relationship's attributes round-trip through serialize/parse") {
    gedcomx::Relationship rel;
    rel.id = "R1";
    rel.type = "http://gedcomx.org/Couple";
    rel.person1Id = "P1";
    rel.person2Id = "P2";
    rel.attributes.push_back({ "AT_1", "Dowry", "Two oxen" });
    rel.attributes.push_back({ "AT_2", "Witness", "Laban" });

    const nlohmann::json serialized = gedcomx::serializeRelationship(rel);
    const gedcomx::Relationship reparsed = gedcomx::parseRelationship(serialized);

    REQUIRE(reparsed.attributes.size() == 2);
    const std::string id0 = reparsed.attributes[0].id;
    const std::string type0 = reparsed.attributes[0].type;
    const std::string value1 = reparsed.attributes[1].value;
    CHECK(id0 == "AT_1");
    CHECK(type0 == "Dowry");
    CHECK(value1 == "Laban");
}

TEST_CASE("A relationship with no attributes writes no attributes key") {
    gedcomx::Relationship rel;
    rel.id = "R1";
    rel.type = "http://gedcomx.org/Couple";
    rel.person1Id = "P1";
    rel.person2Id = "P2";

    const nlohmann::json serialized = gedcomx::serializeRelationship(rel);

    CHECK_FALSE(serialized.contains("attributes"));
    CHECK(gedcomx::parseRelationship(serialized).attributes.empty());
}