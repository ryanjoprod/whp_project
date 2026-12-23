#include <doctest/doctest.h>

#include <string>

#include "gedcomx/date_parts.h"
#include "calendar/hebrew_calendar.h"

namespace {
	long long greg(int y, int m, int d) {
		return *gedcomx::julianDayNumber({ y, m, d }, "Gregorian");
	}
}

TEST_CASE("Leap years follow the 19-year cycle") {
	CHECK(cal::hebrewLeapYear(5782));
	CHECK(cal::hebrewLeapYear(5784));
	CHECK(cal::hebrewLeapYear(5787));
	CHECK_FALSE(cal::hebrewLeapYear(5783));
	CHECK_FALSE(cal::hebrewLeapYear(5785));
	CHECK_FALSE(cal::hebrewLeapYear(5786));
}

TEST_CASE("Year lengths match the published calendar") {
	CHECK(cal::hebrewDaysInYear(5782) == 384);
	CHECK(cal::hebrewDaysInYear(5783) == 355);
	CHECK(cal::hebrewDaysInYear(5784) == 383);
	CHECK(cal::hebrewDaysInYear(5785) == 355);
	CHECK(cal::hebrewDaysInYear(5786) == 354);
	CHECK(cal::hebrewDaysInYear(5787) == 385);
}

TEST_CASE("Every year in one of the six allowed lengths") {
	bool allowed = true;
	for (int y = 1; y <= 6000; ++y) {
		const int n = cal::hebrewDaysInYear(y);
		const bool ok = n == 353 || n == 354 || n == 355 || n == 383 || n == 384 || n == 385;
		if (!ok) allowed = false;
	}
}

TEST_CASE("Month lengths: Cheshvan and Kislev change, Adar I is leap years only") {
	CHECK(cal::hebrewDaysInMonth(5783, 2) == 30);  // a complete year (355)
	CHECK(cal::hebrewDaysInMonth(5786, 2) == 29);  // a regular year (354)
	CHECK(cal::hebrewDaysInMonth(5784, 3) == 29);  // a deficient year (383)
	CHECK(cal::hebrewDaysInMonth(5782, 3) == 30);  // a regular leap year (384)
	CHECK(cal::hebrewDaysInMonth(5784, 6) == 30);  // Adar I
	CHECK(cal::hebrewDaysInMonth(5785, 6) == 0);  // no Adar I in a plain year
	CHECK(cal::hebrewDaysInMonth(5785, 7) == 29);
	CHECK(cal::hebrewDaysInMonth(5785, 1) == 30);
	CHECK(cal::hebrewDaysInMonth(5785, 13) == 29);
	CHECK(cal::hebrewDaysInMonth(5785, 0) == 0);
	CHECK(cal::hebrewDaysInMonth(5785, 14) == 0);
}

TEST_CASE("Known dates match the Gregorian calendar") {
	CHECK(*cal::hebrewToJdn(5785, 1, 1) == greg(2024, 10, 3));  // Rosh Hashanah 5785
	CHECK(*cal::hebrewToJdn(5784, 8, 15) == greg(2024, 4, 23));  // first day of Passover 5784
	CHECK(*cal::hebrewToJdn(5784, 6, 1) == greg(2024, 2, 10));  // 1 Adar I 5784
	CHECK(*cal::hebrewToJdn(5784, 7, 1) == greg(2024, 3, 11));  // 1 Adar II 5784
	CHECK(*cal::hebrewToJdn(5783, 7, 1) == greg(2023, 2, 22));  // 1 Adar 5783
	CHECK(*cal::hebrewToJdn(5785, 2, 30) == greg(2024, 12, 1));  // 30 Cheshvan 5785
	CHECK(*cal::hebrewToJdn(5782, 3, 30) == greg(2021, 12, 4));  // 30 Kislev 5782
	CHECK(*cal::hebrewToJdn(5785, 13, 29) == greg(2025, 9, 22));  // the last day of 5785
}

TEST_CASE("A missing month or day counts as the first") {
	CHECK(*cal::hebrewToJdn(5785, 0, 0) == *cal::hebrewToJdn(5785, 1, 1));
	CHECK(*cal::hebrewToJdn(5785, 8, 0) == *cal::hebrewToJdn(5785, 8, 1));
}

TEST_CASE("Impossible dates have no value") {
	CHECK_FALSE(cal::hebrewToJdn(0, 1, 1).has_value());
	CHECK_FALSE(cal::hebrewToJdn(-5, 1, 1).has_value());
	CHECK_FALSE(cal::hebrewToJdn(5785, 6, 1).has_value());  // Adar I in a plain year
	CHECK_FALSE(cal::hebrewToJdn(5786, 2, 30).has_value());  // Cheshvan has 29 days in 5786
	CHECK_FALSE(cal::hebrewToJdn(5785, 1, 31).has_value());
	CHECK_FALSE(cal::hebrewToJdn(5785, 14, 1).has_value());
}

TEST_CASE("The days of every year follow each other with no gap") {
	bool contiguous = true;
	for (int y = 1; y <= 6000; ++y) {
		long long expected = *cal::hebrewToJdn(y, 1, 1);
		for (int m = 1; m <= 13; ++m) {
			const int n = cal::hebrewDaysInMonth(y, m);
			if (n == 0) continue;
			if (*cal::hebrewToJdn(y, m, 1) != expected) contiguous = false;
			expected += n;
		}	
		if (expected != *cal::hebrewToJdn(y + 1, 1, 1)) contiguous = false;
	}
	CHECK(contiguous);
}

TEST_CASE("Month names: Adar is one month in a plain year and two in a leap year") {
	CHECK(std::string(cal::hebrewMonthName(5785, 1)) == "Tishrei");
	CHECK(std::string(cal::hebrewMonthName(5785, 7)) == "Adar");
	CHECK(std::string(cal::hebrewMonthName(5784, 6)) == "Adar I");
	CHECK(std::string(cal::hebrewMonthName(5784, 7)) == "Adar II");
	CHECK(std::string(cal::hebrewMonthName(5785, 13)) == "Elul");
	CHECK(std::string(cal::hebrewMonthName(0, 7)) == "Adar II"); // no year yet
	CHECK(std::string(cal::hebrewMonthName(5785, 0)).empty());
	CHECK(std::string(cal::hebrewMonthName(5785, 14)).empty());
}