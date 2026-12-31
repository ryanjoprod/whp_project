#include <doctest/doctest.h>

#include "event_picker_logic.h"

namespace {
gedcomx::Event makeEvent(const std::string &id, const std::string &type,
                         const std::string &person,
                         std::optional<long long> sort) {
  gedcomx::Event e;
  e.id = id;
  e.type = type;
  e.roles.push_back({"", person, "", {}});
  e.date.sortValue = sort;
  return e;
}

std::vector<whp::EventRow> threeEvents() {
  return whp::eventRows(
      {
          makeEvent("E1", "http://gedcomx.org/Burial", "S1:A", 200),
          makeEvent("E2", "Flood", "S1:B", std::nullopt),
          makeEvent("E3", "http://gedcomx.org/Birth", "S1:C", 100),
      },
      {{"S1:A", "Seth"}, {"S1:B", "Noah"}}, {}, "");
}

std::string order(const std::vector<const whp::EventRow *> &rows) {
  std::string ids;
  for (const auto *r : rows)
    ids += r->id + " ";
  return ids;
}
} // namespace

TEST_CASE(
    "eventRows names the participants and leaves out the person's own events") {
  const auto rows = threeEvents();
  CHECK_EQ(rows[0].type, "Burial");
  CHECK_EQ(rows[0].participants, "Seth");
  CHECK_EQ(rows[2].participants, "(unnamed)");
  CHECK(whp::eventRows({makeEvent("E1", "Flood", "S1:A", 1)}, {}, {}, "S1:A")
            .empty());
}

TEST_CASE("visibleEventRows filters on any column") {
  const auto rows = threeEvents();
  CHECK_EQ(
      order(whp::visibleEventRows(rows, "noah", whp::EventColumn::Type, true)),
      "E2 ");
  CHECK_EQ(
      order(whp::visibleEventRows(rows, "BUR", whp::EventColumn::Type, true)),
      "E1 ");
}

TEST_CASE("visibleEventRows keeps unknown dates last in both directions") {
  const auto rows = threeEvents();
  CHECK_EQ(order(whp::visibleEventRows(rows, "", whp::EventColumn::Date, true)),
           "E3 E1 E2 ");
  CHECK_EQ(
      order(whp::visibleEventRows(rows, "", whp::EventColumn::Date, false)),
      "E1 E3 E2 ");
}
