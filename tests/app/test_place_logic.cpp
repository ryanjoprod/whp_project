#include <doctest/doctest.h>

#include "gedcomx/date_parts.h"
#include "place_logic.h"

namespace {
	gedcomx::PlaceDescription makePlace(const std::string& id, const std::string& name, const std::string parent = "") {
		gedcomx::PlaceDescription p;
		p.id = id;
		if (!name.empty()) p.names.push_back({ "", name,{} });
		if (!parent.empty()) p.jurisdictions.push_back({ parent,{} });
		return p;
	}

	std::vector<gedcomx::PlaceDescription> virginia() {
		return { makePlace("VA", "Virginia"), makePlace("FC", "Fairfax County", "VA"), makePlace("FX", "Fairfax", "FC") };
	}
}

TEST_CASE("placeTitle walks up the first parent chain") {
	const auto places = virginia();
	const auto index = whp::indexPlaces(places);
	CHECK_EQ(whp::placeTitle(places[2], index), "Fairfax, Fairfax County, Virginia");
	CHECK_EQ(whp::placeTitle(places[0], index), "Virginia");
}

TEST_CASE("placeTitle stops at a missing parent and on a loop") {
	std::vector<gedcomx::PlaceDescription> places = { makePlace("X", "Orphan", "GONE") };
	CHECK_EQ(whp::placeTitle(places[0], whp::indexPlaces(places)), "Orphan");

	places = { makePlace("A", "A", "B"), makePlace("B", "B", "A") };
	CHECK_EQ(whp::placeTitle(places[0], whp::indexPlaces(places)), "A, B");
}

TEST_CASE("placeTitle handles unnamed and unsaved places") {
	const auto places = virginia();
	const auto index = whp::indexPlaces(places);
	CHECK_EQ(whp::placeTitle(makePlace("N", ""), index), "(unnamed place)");
	CHECK_EQ(whp::placeTitle(makePlace("", "Reston", "FC"), index), "Reston, Fairfax County, Virginia");
}

TEST_CASE("placeDescendants lists everything below, never the place itself") {
	const auto places = virginia();
	const std::unordered_set<std::string> below = { "FC", "FX" };
	CHECK(whp::placeDescendants("VA", places) == below);
	CHECK(whp::placeDescendants("FX", places).empty());
}

TEST_CASE("placeDescendants ends on a loop in bad data") {
	const std::vector<gedcomx::PlaceDescription> places = { makePlace("A", "A", "B"), makePlace("B", "B", "A") };
	const std::unordered_set<std::string> expected = { "B" };
	CHECK(whp::placeDescendants("A", places) == expected);
}

TEST_CASE("parseCoordinate") {
	std::optional<double> v;
	CHECK(whp::parseCoordinate("", 90, v).empty());
	CHECK(!v.has_value());

	CHECK(whp::parseCoordinate(" 38.8462 ", 90, v).empty());
	REQUIRE(v.has_value());
	CHECK(*v == doctest::Approx(38.8462));

	CHECK(!whp::parseCoordinate("abc", 90, v).empty());
	CHECK(!v.has_value());
	CHECK(!whp::parseCoordinate("12.5x", 90, v).empty());
	CHECK(!whp::parseCoordinate("nan", 90, v).empty());
	CHECK(!whp::parseCoordinate("91", 90, v).empty());
	CHECK(!whp::parseCoordinate("-181", 180, v).empty());
	CHECK(whp::parseCoordinate("-180", 180, v).empty());
}

TEST_CASE("formatCoordinate trims trailing zeros") {
	CHECK_EQ(whp::formatCoordinate(38.8462), "38.8462");
	CHECK_EQ(whp::formatCoordinate(-77.3), "-77.3");
	CHECK_EQ(whp::formatCoordinate(5.0), "5");
	CHECK_EQ(whp::formatCoordinate(-0.0), "0");
}

TEST_CASE("validatePlace") {
	CHECK(whp::validatePlace(makePlace("A", "Fairfax", "B")).empty());
	CHECK(!whp::validatePlace(makePlace("A", "")).empty());
	CHECK(!whp::validatePlace(makePlace("A", "   ")).empty());
	CHECK(!whp::validatePlace(makePlace("A", "Fairfax", "A")).empty());

	auto blankUrl = makePlace("A", "Fairfax");
	blankUrl.urls.push_back({ "  ", "", "" });
	CHECK(!whp::validatePlace(blankUrl).empty());

	auto noParent = makePlace("A", "Fairfax");
	noParent.jurisdictions.push_back({ "",{} });
	CHECK(!whp::validatePlace(noParent).empty());
}