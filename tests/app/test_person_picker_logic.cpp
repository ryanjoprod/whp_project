#include <doctest/doctest.h>

#include "person_picker_logic.h"

namespace {
std::vector<whp::PersonRow> threePeople() {
  gedcomx::SourceDescription source;
  source.id = "S1";
  source.abbreviation = "JPS";

  return whp::personRows(
      {
          {"S1:A", "S1", "Seth", "", "http://gedcomx.org/Male", "130", 200},
          {"S1:B", "S1", "Eve", "Chavah", "http://gedcomx.org/Female", "",
           std::nullopt},
          {"S1:C", "S1", "Adam", "", "http://gedcomx.org/Male", "1", 100},
      },
      {source});
}

std::string order(const std::vector<const whp::PersonRow *> &rows) {
  std::string names;
  for (const auto *r : rows)
    names += r->name + " ";
  return names;
}
} // namespace

TEST_CASE("personRows show the gender and source in short form") {
  const auto rows = threePeople();
  CHECK_EQ(rows[0].gender, "Male");
  CHECK_EQ(rows[0].source, "JPS");
  CHECK_EQ(rows[0].birth, "130");
}

TEST_CASE("visiblePersonRows filters on any name and skips excluded people") {
  const auto rows = threePeople();
  CHECK_EQ(order(whp::visiblePersonRows(rows, "chav", {},
                                        whp::PersonColumn::Name, true)),
           "Eve ");
  CHECK_EQ(order(whp::visiblePersonRows(rows, "", {"S1:C"},
                                        whp::PersonColumn::Name, true)),
           "Eve Seth ");
}

TEST_CASE(
    "visiblePersonRows keeps unknown birth dates last in both directions") {
  const auto rows = threePeople();
  CHECK_EQ(order(whp::visiblePersonRows(rows, "", {}, whp::PersonColumn::Birth,
                                        true)),
           "Adam Seth Eve ");
  CHECK_EQ(order(whp::visiblePersonRows(rows, "", {}, whp::PersonColumn::Birth,
                                        false)),
           "Seth Adam Eve ");
}
