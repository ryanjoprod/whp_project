#pragma once

#include <optional>

namespace gedcomx {
	// The Hebrew calendar (the standard fixed arithmetic calendar). Months are numbered from Tishrei, so the
	// number order is the order in the year. The number always means the same month:
	//   1 Tishrei  2 Cheshvan  3 Kislev  4 Tevet  5 Shevat  6 Adar I (leap years only)
	//   7 Adar II (in a year that is not a leap year, the one Adar)  8 Nisan  9 Iyar  10 Sivan  11 Tammuz  12 Av  13 Elul
	bool hebrewLeapYear(int year);
	int hebrewDaysInYear(int year);  // 353, 354, 355, 383, 384, or 385
	int hebrewDaysInMonth(int year, int month);  // 0 when the month does not exist that year (month 6 in a plain year, or out of 1..13)

	// "Tishrei", ..., "Adar I", "Adar II" (just "Adar" in a plain year), ..., "Elul". "" when month is not 1..13.
	const char* hebrewMonthName(int year, int month);

	// Julian Day Number of a day. Missing month or day (0) count as 1. nullopt for year < 1 or an impossible date.
	std::optional<long long> hebrewToJdn(int year, int month, int day);

	struct HebrewDate {
		int year = 0;
		int month = 0;
		int day = 0;
	};

	// The reverse of hebrewToJdn. nullopt for a day before 1 Tishrei of year 1.
	std::optional<HebrewDate> hebrewFromJdn(long long jdn);
}