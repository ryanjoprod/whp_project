#include <doctest/doctest.h>

#include "date_edit.h"

namespace {
gedcomx::DateParts regular(int y, int m = 0, int d = 0) {
  gedcomx::DateParts p;
  p.start = {y, m, d};
  return p;
}

gedcomx::DateParts hebrew(int y, int m = 0, int d = 0) {
  gedcomx::DateParts p = regular(y, m, d);
  p.calendar = "Hebrew";
  return p;
}

bool same(const gedcomx::SimpleDate &d, int y, int m, int day) {
  return d.year == y && d.month == m && d.day == day;
}
} // namespace

TEST_CASE("Validation catch impossible days, months, and orders") {
  CHECK(whp::validateDateParts(regular(1900, 2, 29)) !=
        ""); // 1900 was not a leap year
  CHECK(whp::validateDateParts(regular(2000, 2, 20)) == "");
  CHECK(whp::validateDateParts(regular(1900, 4, 31)) != "");
  CHECK(whp::validateDateParts(regular(1900, 13, 1)) != "");
  CHECK(whp::validateDateParts(regular(1900, 0, 5)) !=
        ""); // a day needs a month
  CHECK(whp::validateDateParts(regular(0, 5, 0)) !=
        ""); // a month needs a year

  auto julianLeap = regular(1900, 2, 29);
  julianLeap.calendar = "Julian";
  CHECK(whp::validateDateParts(julianLeap) ==
        ""); // but it was one in the Julian calendar
}

TEST_CASE("An empty date and text-only are valid; other kinds need a year") {
  CHECK(whp::validateDateParts(gedcomx::DateParts()) == "");

  gedcomx::DateParts text;
  text.kind = gedcomx::DateKind::TextOnly;
  text.text = "Easter 1832";
  CHECK(whp::validateDateParts(text) == "");

  gedcomx::DateParts about;
  about.kind = gedcomx::DateKind::About;
  CHECK(whp::validateDateParts(about) != "");
}

TEST_CASE("A range or span must end after it starts") {
  gedcomx::DateParts p;
  p.kind = gedcomx::DateKind::Range;
  p.start = {1910, 0, 0};
  p.stop = {1900, 0, 0};
  CHECK(whp::validateDateParts(p) != "");

  p.stop = {1910, 0, 0};
  CHECK(whp::validateDateParts(p) == ""); // the same year is allowed

  p.stop = {0, 0, 0};
  CHECK(whp::validateDateParts(p) != ""); // an end is required
}

TEST_CASE("Hebrew dates are checked against the Hebrew calendar") {
  CHECK(whp::validateDateParts(hebrew(5785, 7, 29)).empty());
  CHECK_FALSE(whp::validateDateParts(hebrew(5785, 7, 30))
                  .empty()); // Adar has 29 days
  CHECK_FALSE(whp::validateDateParts(hebrew(5785, 6, 1))
                  .empty()); // no Adar I in a plain year
  CHECK(whp::validateDateParts(hebrew(5784, 6, 30))
            .empty()); // Adar I has 30 days
  CHECK_FALSE(whp::validateDateParts(hebrew(5786, 2, 30))
                  .empty()); // Cheshvan 586 has 29 days
  CHECK(whp::validateDateParts(hebrew(5783, 2, 30))
            .empty()); // and 30 in 5783
  CHECK_FALSE(whp::validateDateParts(hebrew(5785, 14, 1)).empty());
}

TEST_CASE("A full date converts to the same day and back") {
  const auto g = whp::convertCalendar(hebrew(5785, 1, 1), "");
  CHECK(same(g.parts.start, 2024, 10, 3));
  CHECK(same(whp::convertCalendar(g.parts, "Hebrew").parts.start, 5785, 1,
             1));
}

TEST_CASE("A partial year becomes a Range; After uses the last day") {
  const auto year = whp::convertCalendar(hebrew(5785), "");
  CHECK(year.parts.kind == gedcomx::DateKind::Range);
  CHECK(same(year.parts.start, 2024, 10, 3));
  CHECK(same(year.parts.stop, 2025, 9, 22));

  auto after = hebrew(5785);
  after.kind = gedcomx::DateKind::After;
  CHECK(same(whp::convertCalendar(after, "").parts.start, 2025, 9, 22));
}

TEST_CASE("A date before the Hebrew calendar is refused") {
  const auto early = whp::convertCalendar(regular(-4000, 1, 1), "Hebrew");
  CHECK(early.change == whp::CalendarChange::OutOfRange);
}
