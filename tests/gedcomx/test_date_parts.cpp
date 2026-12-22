#include <doctest/doctest.h>

#include "gedcomx/date_parts.h"
#include "gedcomx/hebrew_calendar.h"

namespace {
	gedcomx::DateParts regular(int y, int m = 0, int d = 0) {
		gedcomx::DateParts p;
		p.start = { y, m, d };
		return p;
	}

	gedcomx::DateParts hebrew(int y, int m = 0, int d = 0) {
		gedcomx::DateParts p = regular(y, m, d);
		p.calendar = "Hebrew";
		return p;
	}
}

TEST_CASE("Julian Day Number match know values") {
	CHECK(*gedcomx::julianDayNumber({ 2000, 1, 1 }, "") == 2451545);
	CHECK(*gedcomx::julianDayNumber({ 1900,1, 1 }, "Gregorian") == 2415021);
	CHECK(*gedcomx::julianDayNumber({ 1999, 12, 19 }, "Julian") == 2451545);  // the same day as 2000-01-01
	CHECK(*gedcomx::julianDayNumber({ 1, 1, 1 }, "Julian") == 1721424);
	CHECK(*gedcomx::julianDayNumber({ -1, 1, 1 }, "Julian") == 1721058);  // 1 BC is year 0: a leap year
}

TEST_CASE("A missing month or day counts as the first") {
	CHECK(*gedcomx::julianDayNumber({ 1900, 5, 0 }, "") == *gedcomx::julianDayNumber({ 1900, 5, 1 }, ""));
	CHECK(*gedcomx::julianDayNumber({ 1900, 0, 0 }, "") == *gedcomx::julianDayNumber({ 1900, 1, 1 }, ""));
}

TEST_CASE("No sort value without a year or for calendars not converted yet") {
	CHECK_FALSE(gedcomx::julianDayNumber({ 0, 5, 5 }, "").has_value());
	CHECK(gedcomx::julianDayNumber({ 5760, 1, 1 }, "Hebrew").has_value());
}

TEST_CASE("Validation catch impossible days, months, and orders") {
	CHECK(gedcomx::validateDateParts(regular(1900, 2, 29)) != "");  // 1900 was not a leap year
	CHECK(gedcomx::validateDateParts(regular(2000, 2, 20)) == "");
	CHECK(gedcomx::validateDateParts(regular(1900, 4, 31)) != "");
	CHECK(gedcomx::validateDateParts(regular(1900, 13, 1)) != "");
	CHECK(gedcomx::validateDateParts(regular(1900, 0, 5)) != "");  // a day needs a month
	CHECK(gedcomx::validateDateParts(regular(0, 5, 0)) != "");  // a month needs a year

	auto julianLeap = regular(1900, 2, 29);
	julianLeap.calendar = "Julian";
	CHECK(gedcomx::validateDateParts(julianLeap) == "");  // but it was one in the Julian calendar
}

TEST_CASE("An empty date and text-only are valid; other kinds need a year") {
	CHECK(gedcomx::validateDateParts(gedcomx::DateParts()) == "");

	gedcomx::DateParts text;
	text.kind = gedcomx::DateKind::TextOnly;
	text.text = "Easter 1832";
	CHECK(gedcomx::validateDateParts(text) == "");

	gedcomx::DateParts about;
	about.kind = gedcomx::DateKind::About;
	CHECK(gedcomx::validateDateParts(about) != "");
}

TEST_CASE("A range or span must end after it starts") {
	gedcomx::DateParts p;
	p.kind = gedcomx::DateKind::Range;
	p.start = { 1910, 0, 0 };
	p.stop = { 1900, 0, 0 };
	CHECK(gedcomx::validateDateParts(p) != "");

	p.stop = { 1910, 0, 0 };
	CHECK(gedcomx::validateDateParts(p) == "");  // the same year is allowed

	p.stop = { 0, 0, 0 };
	CHECK(gedcomx::validateDateParts(p) != "");  // an end is required
}

TEST_CASE("Text and formal dates for every kind") {
	gedcomx::DateParts p = regular(1900, 5, 5);
	CHECK(gedcomx::displayText(p) == "5 May 1900");
	CHECK(gedcomx::formalDate(p) == "+1900-05-05");

	p.start = { 1900, 5, 0 };
	CHECK(gedcomx::displayText(p) == "May 1900");
	CHECK(gedcomx::formalDate(p) == "+1900-05");

	p.start = { 1900, 0, 0 };
	p.kind = gedcomx::DateKind::About;
	CHECK(gedcomx::displayText(p) == "about 1900");
	CHECK(gedcomx::formalDate(p) == "A+1900");

	p.kind = gedcomx::DateKind::Before;
	CHECK(gedcomx::displayText(p) == "before 1900");
	CHECK(gedcomx::formalDate(p) == "/+1900");

	p.kind = gedcomx::DateKind::After;
	CHECK(gedcomx::formalDate(p) == "+1900/");

	p.kind = gedcomx::DateKind::Range;
	p.stop = { 1910, 0, 0 };
	CHECK(gedcomx::displayText(p) == "between 1900 and 1910");
	CHECK(gedcomx::formalDate(p) == "+1900/+1910");

	p.kind = gedcomx::DateKind::Span;
	CHECK(gedcomx::displayText(p) == "from 1900 to 1910");
	CHECK(gedcomx::formalDate(p) == "+1900/+1910");
}

TEST_CASE("Quality, calendar and BC show in the text") {
	gedcomx::DateParts p = regular(-44, 3, 15);
	CHECK(gedcomx::displayText(p) == "15 March 44 BC");
	CHECK(gedcomx::formalDate(p) == "-0044-03-15");

	p = regular(1582, 10, 5);
	p.calendar = "Julian";
	p.quality = "estimated";
	CHECK(gedcomx::displayText(p) == "estimated 5 October 1582 (Julian)");
}

TEST_CASE("toDate fills all five fields, and text-only keeps just the words") {
	auto d = gedcomx::toDate(regular(2000, 1, 1));
	CHECK(d.original == "1 January 2000");
	CHECK(d.formal == "+2000-01-01");
	CHECK(d.calendar.empty());
	REQUIRE(d.sortValue.has_value());
	CHECK(*d.sortValue == 2451545);

	gedcomx::DateParts text;
	text.kind = gedcomx::DateKind::TextOnly;
	text.text = "Easter 1832";
	auto t = gedcomx::toDate(text);
	CHECK(t.original == "Easter 1832");
	CHECK(t.formal.empty());
	CHECK_FALSE(t.sortValue.has_value());
}

TEST_CASE("toDate writes Gregorian as an empty calendar, and an empty date as nothing") {
	auto p = regular(1900, 1, 1);
	p.calendar = "Gregorian";
	CHECK(gedcomx::toDate(p).calendar.empty());

	auto empty = gedcomx::toDate(gedcomx::DateParts());
	CHECK(empty.original.empty());
	CHECK(empty.formal.empty());
	CHECK_FALSE(empty.sortValue.has_value());
}

TEST_CASE("Every kind survives toDate and fromDate") {
	using gedcomx::DateKind;
	const DateKind kinds[] = { DateKind::Regular, DateKind::About, DateKind::Before, DateKind::After, DateKind::Range, DateKind::Span };

	for (DateKind kind : kinds) {
		gedcomx::DateParts p;
		p.kind = kind;
		p.start = { 1900, 5, 5 };
		if (kind == DateKind::Range || kind == DateKind::Span) p.stop = { 1910, 6, 0 };
		p.quality = "estimated";
		p.calendar = "Julian";

		auto back = gedcomx::fromDate(gedcomx::toDate(p));

		CHECK(back.kind == kind);
		CHECK(back.start.year == 1900);
		CHECK(back.start.month == 5);
		CHECK(back.start.day == 5);
		CHECK(back.stop.year == p.stop.year);
		CHECK(back.stop.month == p.stop.month);
		CHECK(back.quality == "estimated");
		CHECK(back.calendar == "Julian");
	}
}

TEST_CASE("A date from another program readsd as its kind, or as text when it is not understood") {
	gedcomx::Date standard;
	standard.original = "5 May 1900";
	standard.formal = "+1900-05-05";
	auto p = gedcomx::fromDate(standard);
	CHECK(p.kind == gedcomx::DateKind::Regular);
	CHECK(p.start.month == 5);

	gedcomx::Date bc;
	bc.formal = "-0044-03-15";
	CHECK(gedcomx::fromDate(bc).start.year == -44);

	gedcomx::Date duration;
	duration.original = "for five years";
	duration.formal = "P5Y";
	auto text = gedcomx::fromDate(duration);
	CHECK(text.kind == gedcomx::DateKind::TextOnly);
	CHECK(text.text == "for five years");

	gedcomx::Date wordsOnly;
	wordsOnly.original = "sometime in spring";
	CHECK(gedcomx::fromDate(wordsOnly).kind == gedcomx::DateKind::TextOnly);

	CHECK(gedcomx::fromDate(gedcomx::Date()).kind == gedcomx::DateKind::Regular);  // an empty date
}

TEST_CASE("A full Hebrew date ends in AM and has no calendar label") {
	const std::string full = "10 Shevat 5625 AM";
	const std::string monthYear = "Shevat 5625 AM";
	CHECK(gedcomx::displayText(hebrew(5625, 5, 10)) == full);
	CHECK(gedcomx::displayText(hebrew(5625, 5)) == monthYear);
}

TEST_CASE("A bare Hebrew year starts with AM and keeps the label") {
	const std::string expected = "AM 5625 (Hebrew)";
	CHECK(gedcomx::displayText(hebrew(5625)) == expected);
}

TEST_CASE("Quality and kinds work around the Hebrew text") {
	gedcomx::DateParts p = hebrew(5625, 5, 10);
	p.quality = "estimated";
	const std::string estimated = "estimated 10 Shevat 5625 AM";
	CHECK(gedcomx::displayText(p) == estimated);

	p = hebrew(5625, 5, 10);
	p.kind = gedcomx::DateKind::About;
	const std::string about = "about 10 Shevat 5625 AM";
	CHECK(gedcomx::displayText(p) == about);
}

TEST_CASE("A Hebrew range or span is labelled only when a part is a bare year") {
	gedcomx::DateParts p = hebrew(5625, 5, 10);
	p.kind = gedcomx::DateKind::Range;
	p.stop = { 5625, 7, 2 };
	const std::string full = "between 10 Shevat 5625 AM and 2 Adar 5625 AM";
	CHECK(gedcomx::displayText(p) == full);

	p.kind = gedcomx::DateKind::Span;
	const std::string span = "from 10 Shevat 5625 AM to 2 Adar 5625 AM";
	CHECK(gedcomx::displayText(p) == span);

	p.start = { 5625, 0, 0 };
	p.stop = { 5630, 0, 0 };
	const std::string bare = "from AM 5625 to AM 5630 (Hebrew)";
	CHECK(gedcomx::displayText(p) == bare);

	p.start = { 5625, 5, 10 };  // a full start with a bare end still gets the label
	const std::string mixed = "from 10 Shevat 5625 AM to AM 5630 (Hebrew)";
	CHECK(gedcomx::displayText(p) == mixed);
}

TEST_CASE("Other calendars keep their label and plain text") {
	gedcomx::DateParts p = regular(1582, 10, 5);
	p.calendar = "Julian";
	const std::string julian = "5 October 1582 (Julian)";
	CHECK(gedcomx::displayText(p) == julian);

	p.calendar = "Persian";
	const std::string persian = "5 October 1582 (Persian)";
	CHECK(gedcomx::displayText(p) == persian);
}

TEST_CASE("A Hebrew date keeps its calendar and formal form through toDate and fromDate") {
	const auto d = gedcomx::toDate(hebrew(5625, 5, 10));
	CHECK(d.original == "10 Shevat 5625 AM");
	CHECK(d.formal == "+5625-05-10");
	CHECK(d.calendar == "Hebrew");
	REQUIRE(d.sortValue.has_value());
	CHECK(*d.sortValue == *gedcomx::hebrewToJdn(5625, 5, 10));

	const auto back = gedcomx::fromDate(d);
	CHECK(back.calendar == "Hebrew");
	CHECK(back.kind == gedcomx::DateKind::Regular);
	CHECK(back.start.year == 5625);
	CHECK(back.start.month == 5);
	CHECK(back.start.day == 10);
}

TEST_CASE("Hebrew month names appear in the text") {
	const std::string leap = "1 Adar I 5784 AM";
	const std::string plain = "1 Adar 5785 AM";
	const std::string second = "1 Adar II 5784 AM";
	CHECK(gedcomx::displayText(hebrew(5784, 6, 1)) == leap);
	CHECK(gedcomx::displayText(hebrew(5785, 7, 1)) == plain);
	CHECK(gedcomx::displayText(hebrew(5784, 7, 1)) == second);
}

TEST_CASE("Hebrew dates are checked against the Hebrew calendar") {
	CHECK(gedcomx::validateDateParts(hebrew(5785, 7, 29)).empty());
	CHECK_FALSE(gedcomx::validateDateParts(hebrew(5785, 7, 30)).empty());  // Adar has 29 days
	CHECK_FALSE(gedcomx::validateDateParts(hebrew(5785, 6, 1)).empty());  // no Adar I in a plain year
	CHECK(gedcomx::validateDateParts(hebrew(5784, 6, 30)).empty());  // Adar I has 30 days
	CHECK_FALSE(gedcomx::validateDateParts(hebrew(5786, 2, 30)).empty());  // Cheshvan 586 has 29 days
	CHECK(gedcomx::validateDateParts(hebrew(5783, 2, 30)).empty());  // and 30 in 5783
	CHECK_FALSE(gedcomx::validateDateParts(hebrew(5785, 14, 1)).empty());
}

TEST_CASE("A Hebrew date gets a sort value, a bare year sorts as the new year") {
	const auto year = gedcomx::toDate(hebrew(5785));
	REQUIRE(year.sortValue.has_value());
	CHECK(*year.sortValue == *gedcomx::hebrewToJdn(5785, 1, 1));
	const auto later = gedcomx::toDate(hebrew(5785, 8, 15));
	REQUIRE(later.sortValue.has_value());
	CHECK(*later.sortValue > *year.sortValue);
}

namespace {
	bool same(const gedcomx::SimpleDate& d, int y, int m, int day) {
		return d.year == y && d.month == m && d.day == day;
	}
}

TEST_CASE("A full date converts to the same day and back") {
	const auto toGregorian = gedcomx::convertCalendar(hebrew(5785, 1, 1), "");
	CHECK(toGregorian.change == gedcomx::CalendarChange::Converted);
	CHECK(toGregorian.parts.kind == gedcomx::DateKind::Regular);
	CHECK(same(toGregorian.parts.start, 2024, 10, 3));

	const auto back = gedcomx::convertCalendar(toGregorian.parts, "Hebrew");
	CHECK(same(back.parts.start, 5785, 1, 1));

	CHECK(same(gedcomx::convertCalendar(regular(2000, 1, 1), "Julian").parts.start, 1999, 12, 19));
	CHECK(same(gedcomx::convertCalendar(regular(1900, 3, 13), "Julian").parts.start, 1900, 2, 29));  // a Julian leap day
}

TEST_CASE("Day numbers round trip in all three calendars") {
	for (const char* calendar : { "Gregorian", "Julian", "Hebrew" }) {
		for (long long jdn = 2450000; jdn < 2453000; ++jdn) {  // over eight years, with Hebrew leap years
			const auto date = gedcomx::fromJulianDayNumber(jdn, calendar);
			REQUIRE(date.has_value());
			REQUIRE(gedcomx::julianDayNumber(*date, calendar) == jdn);
		}
		for (long long jdn = 1720000; jdn < 1722000; ++jdn) {  // across 1 BC to AD 1
			const auto date = gedcomx::fromJulianDayNumber(jdn, calendar);
			REQUIRE(date.has_value());
			REQUIRE(gedcomx::julianDayNumber(*date, calendar) == jdn);
		}
	}
	CHECK(same(*gedcomx::fromJulianDayNumber(1721057, "Julian"), -2, 12, 31));
	CHECK_FALSE(gedcomx::fromJulianDayNumber(347997, "Hebrew").has_value());
	CHECK(same(*gedcomx::fromJulianDayNumber(347998, "Hebrew"), 1, 1, 1));
}

TEST_CASE("A partial Regular date becomes a Range of full days") {
	const auto year = gedcomx::convertCalendar(hebrew(5785), "");
	CHECK(year.change == gedcomx::CalendarChange::Widened);
	CHECK(year.parts.kind == gedcomx::DateKind::Range);
	CHECK(same(year.parts.start, 2024, 10, 3));
	CHECK(same(year.parts.stop, 2025, 9, 22));

	const auto month = gedcomx::convertCalendar(regular(2000, 2), "Julian");
	CHECK(same(month.parts.start, 2000, 1, 19));
	CHECK(same(month.parts.stop, 2000, 2, 16));
}

TEST_CASE("Ranges widen both ends; Before, After and About keep their kind") {
	auto span = regular(2024);
	span.kind = gedcomx::DateKind::Span;
	span.stop = { 2025, 0, 0 };
	span.quality = "estimated";
	const auto converted = gedcomx::convertCalendar(span, "Julian");
	CHECK(converted.parts.kind == gedcomx::DateKind::Span);
	CHECK(converted.parts.quality == "estimated");
	CHECK(same(converted.parts.start, 2023, 12, 19));
	CHECK(same(converted.parts.stop, 2025, 12, 18));

	auto one = hebrew(5785);
	one.kind = gedcomx::DateKind::Before;
	CHECK(same(gedcomx::convertCalendar(one, "").parts.start, 2024, 10, 3));
	one.kind = gedcomx::DateKind::About;
	CHECK(same(gedcomx::convertCalendar(one, "").parts.start, 2024, 10, 3));
	one.kind = gedcomx::DateKind::After;
	const auto after = gedcomx::convertCalendar(one, "");
	CHECK(after.parts.kind == gedcomx::DateKind::After);
	CHECK(same(after.parts.start, 2025, 9, 22));
}

TEST_CASE("Dates that cannot be converted are relabeled or refused") {
	const auto persian = gedcomx::convertCalendar(regular(1900, 5, 5), "Persian");
	CHECK(persian.change == gedcomx::CalendarChange::Relabeled);
	CHECK(same(persian.parts.start, 1900, 5, 5));

	CHECK(gedcomx::convertCalendar(regular(1900, 4, 31), "Julian").change == gedcomx::CalendarChange::Relabeled);

	const auto tooEarly = gedcomx::convertCalendar(regular(-4000, 1, 1), "Hebrew");
	CHECK(tooEarly.change == gedcomx::CalendarChange::OutOfRange);
	CHECK(tooEarly.parts.calendar.empty());
}
