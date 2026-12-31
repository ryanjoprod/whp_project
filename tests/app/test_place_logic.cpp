#include <doctest/doctest.h>

#include "gedcomx/date_parts.h"
#include "place_logic.h"

namespace {
gedcomx::PlaceDescription makePlace(const std::string &id,
                                    const std::string &name,
                                    const std::string parent = "") {
  gedcomx::PlaceDescription p;
  p.id = id;
  if (!name.empty())
    p.names.push_back({"", name, {}});
  if (!parent.empty())
    p.jurisdictions.push_back({parent, {}});
  return p;
}

std::vector<gedcomx::PlaceDescription> virginia() {
  return {makePlace("VA", "Virginia"), makePlace("FC", "Fairfax County", "VA"),
          makePlace("FX", "Fairfax", "FC")};
}

std::string names(const std::vector<const whp::PlaceRow *> &rows) {
  std::string text;
  for (const auto *r : rows)
    text += r->name + ";";
  return text;
}
} // namespace

TEST_CASE("placeTitle walks up the first parent chain") {
  const auto places = virginia();
  const auto index = whp::indexPlaces(places);
  CHECK_EQ(whp::placeTitle(places[2], index),
           "Fairfax, Fairfax County, Virginia");
  CHECK_EQ(whp::placeTitle(places[0], index), "Virginia");
}

TEST_CASE("placeTitle stops at a missing parent and on a loop") {
  std::vector<gedcomx::PlaceDescription> places = {
      makePlace("X", "Orphan", "GONE")};
  CHECK_EQ(whp::placeTitle(places[0], whp::indexPlaces(places)), "Orphan");

  places = {makePlace("A", "A", "B"), makePlace("B", "B", "A")};
  CHECK_EQ(whp::placeTitle(places[0], whp::indexPlaces(places)), "A, B");
}

TEST_CASE("placeTitle handles unnamed and unsaved places") {
  const auto places = virginia();
  const auto index = whp::indexPlaces(places);
  CHECK_EQ(whp::placeTitle(makePlace("N", ""), index), "(unnamed place)");
  CHECK_EQ(whp::placeTitle(makePlace("", "Reston", "FC"), index),
           "Reston, Fairfax County, Virginia");
}

TEST_CASE("placeDescendants lists everything below, never the place itself") {
  const auto places = virginia();
  const std::unordered_set<std::string> below = {"FC", "FX"};
  CHECK(whp::placeDescendants("VA", places) == below);
  CHECK(whp::placeDescendants("FX", places).empty());
}

TEST_CASE("placeDescendants ends on a loop in bad data") {
  const std::vector<gedcomx::PlaceDescription> places = {
      makePlace("A", "A", "B"), makePlace("B", "B", "A")};
  const std::unordered_set<std::string> expected = {"B"};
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
  blankUrl.urls.push_back({"  ", "", ""});
  CHECK(!whp::validatePlace(blankUrl).empty());

  auto noParent = makePlace("A", "Fairfax");
  noParent.jurisdictions.push_back({"", {}});
  CHECK(!whp::validatePlace(noParent).empty());
}

TEST_CASE("placeRows holds the name, type and full title") {
  auto places = virginia();
  places[0].type = "State";
  const auto rows = whp::placeRows(places);
  REQUIRE_EQ(rows.size(), 3);
  CHECK_EQ(rows[0].type, "State");
  CHECK_EQ(rows[2].name, "Fairfax");
  CHECK_EQ(rows[2].title, "Fairfax, Fairfax County, Virginia");
}

TEST_CASE("visiblePlaceRows filters by title or type, in any case, and skips "
          "excluded places") {
  auto places = virginia();
  places[0].type = "State";
  const auto rows = whp::placeRows(places);
  const auto show = [&](const std::string &filter,
                        const std::unordered_set<std::string> *excluded) {
    return whp::visiblePlaceRows(rows, filter, excluded, whp::PlaceColumn::Name,
                                 true)
        .size();
  };
  CHECK_EQ(show("", nullptr), 3);
  CHECK_EQ(show("COUNTY", nullptr), 2); // the county, and the city inside it
  CHECK_EQ(show("state", nullptr), 1);
  CHECK_EQ(show("ohio", nullptr), 0);
  const std::unordered_set<std::string> excluded{"FX"};
  CHECK_EQ(show("county", &excluded), 1);
}

TEST_CASE("visiblePlaceRows sorts by the chosen column") {
  const auto rows = whp::placeRows(virginia());
  const auto up =
      whp::visiblePlaceRows(rows, "", nullptr, whp::PlaceColumn::Name, true);
  const auto down =
      whp::visiblePlaceRows(rows, "", nullptr, whp::PlaceColumn::Name, false);
  CHECK_EQ(up.front()->name, "Fairfax");
  CHECK_EQ(down.front()->name, "Virginia");
}

TEST_CASE(
    "placeTree nests places inside their parents, siblings in sort order") {
  auto places = virginia();
  places.push_back(makePlace("AR", "Arlington", "VA"));
  const auto rows = whp::placeRows(places);
  const auto tree =
      whp::placeTree(rows, "", nullptr, whp::PlaceColumn::Name, true);
  CHECK_EQ(names(tree.roots), "Virginia;");
  CHECK_EQ(names(tree.children.at("VA")), "Arlington;Fairfax County;");
  CHECK_EQ(names(tree.children.at("FC")), "Fairfax;");
}

TEST_CASE("placeTree keeps the parents above a match and drops the rest") {
  auto places = virginia();
  places[2].type = "City";
  places.push_back(makePlace("AR", "Arlington", "VA"));
  const auto rows = whp::placeRows(places);
  const auto tree =
      whp::placeTree(rows, "city", nullptr, whp::PlaceColumn::Name, true);
  CHECK_EQ(names(tree.roots), "Virginia;");
  CHECK_EQ(names(tree.children.at("VA")), "Fairfax County;");
  CHECK_EQ(names(tree.children.at("FC")), "Fairfax;");
}

TEST_CASE("placeTree still shows places caught in a parent loop") {
  const auto rows =
      whp::placeRows({makePlace("A", "A", "B"), makePlace("B", "B", "A"),
                      makePlace("C", "C", "A")});
  const auto tree =
      whp::placeTree(rows, "", nullptr, whp::PlaceColumn::Name, true);
  CHECK_EQ(names(tree.roots), "A;B;");
  CHECK_EQ(names(tree.children.at("A")), "C;");
}

TEST_CASE("placeAncestors list everything above") {
  const auto rows = whp::placeRows(virginia());
  const std::unordered_set<std::string> above = {"VA", "FC"};
  CHECK(whp::placeAncestors(rows, "FX") == above);
  CHECK(whp::placeAncestors(rows, "VA").empty());
  CHECK(whp::placeAncestors(rows, "").empty());
}
