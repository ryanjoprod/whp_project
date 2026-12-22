#include "gedcomx/hebrew_calendar.h"

namespace gedcomx {
	namespace {
		// Days from the start of the calendar to the day of the year would begin on, before	the length corrections
		// (the molad of Tishrei, with the weekday postponement).
		long long elapsedDays(long long year) {
			const long long monthsElapsed = (235 * year - 234) / 19;
			const long long partsElapsed = 12084 + 13753 * monthsElapsed;
			long long day = 29 * monthsElapsed + partsElapsed / 25920;
			if ((3 * (day + 1)) % 7 < 3) ++day;  // Rosh Hashanah never falls on Sunday, Wednesday or Friday
			return day;
		}

		// Moves the new year by up to two more days so that no year is too short or too long.
		long long yearCorrection(long long year) {
			if (elapsedDays(year + 1) - elapsedDays(year) == 356) return 2;
			if (elapsedDays(year) - elapsedDays(year - 1) == 382) return 1;
			return 0;
		}

		// Julian Day Number of 1 Tishrei of the year. 347998 is 1 Tishrei of year 1.
		long long newYear(long long year) {
			return 347998 + elapsedDays(year) + yearCorrection(year);
		}
	}

	bool hebrewLeapYear(int year) {
		return ((7LL * year + 1) % 19 + 19) % 19 < 7;
	}

	int hebrewDaysInYear(int year) {
		return static_cast<int>(newYear(year + 1) - newYear(year));
	}

	int hebrewDaysInMonth(int year, int month) {
		if (month < 1 || month > 13) return 0;
		const int length = hebrewDaysInYear(year);
		switch (month) {
		case 1: return 30;
		case 2: return length % 10 == 5 ? 30 : 29;  // complete years give Cheshvan 30 days
		case 3: return length % 10 == 3 ? 29 : 30;  // deficient years give Kislev 29 days
		case 4: return 29;
		case 5: return 30;
		case 6: return hebrewLeapYear(year) ? 30 : 0;
		case 7: return 29;
		case 8: return 30;
		case 9: return 29;
		case 10: return 30;
		case 11: return 29;
		case 12: return 30;
		default: return 29;  // 13 Elul
		}
	}

	const char* hebrewMonthName(int year, int month) {
		static const char* const names[13] = {
			"Tishrei", "Cheshvan", "Kislev", "Tevet", "Shevat", "Adar I", "Adar II", "Nisan", "Iyar", "Sivan", "Tammuz", "Av", "Elul"
		};
		if (month < 1 || month > 13) return "";
		if (month == 7 && year >= 1 && !hebrewLeapYear(year)) return "Adar";
		return names[month - 1];
	}

	std::optional<long long> hebrewToJdn(int year, int month, int day) {
		if (year < 1) return std::nullopt;
		const int m = month == 0 ? 1 : month;
		const int d = day == 0 ? 1 : day;
		const int length = hebrewDaysInMonth(year, m);
		if (length == 0 || d < 1 || d > length) return std::nullopt;

		long long jdn = newYear(year);
		for (int earlier = 1; earlier < m; ++earlier)
			jdn += hebrewDaysInMonth(year, earlier);  // a month that does not exist counts 0 days
		return jdn + d - 1;
	}

	std::optional<HebrewDate> hebrewFromJdn(long long jdn) {
		if (jdn < newYear(1)) return std::nullopt;

		// Guess from the average year length, then step to the year that holds the day
		int year = static_cast<int>((jdn - newYear(1)) * 100 / 36525) + 1;
		while (year > 1 && newYear(year) > jdn) --year;
		while (newYear(year + 1) <= jdn) ++year;

		int day = static_cast<int>(jdn - newYear(year)) + 1;
		int month = 1;
		while (day > hebrewDaysInMonth(year, month)) {
			day -= hebrewDaysInMonth(year, month);  // a month that does not exist counts 0 days
			++month;
		}
		return HebrewDate{ year, month, day };
	}
}