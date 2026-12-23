#include <cstdlib>

#include "calendar/calendar.h"
#include "calendar/hebrew_calendar.h"

namespace cal {
std::string Calendar::yearText(int year, bool) const {
  return std::to_string(std::abs(year)) + (year < 0 ? " BC" : "");
}
namespace {
const char *const kMonthNames[12] = {
    "January", "February", "March",     "April",   "May",      "June",
    "July",    "August",   "September", "October", "November", "December"};

// There is no year 0 in what people type (1BC is followed by AD 1), but the
// maths need one.
int astronomicalYear(int year) { return year < 0 ? year + 1 : year; }

class RomanCalendar : public Calendar {
public:
  int monthsInYear(int) const override { return 12; }

  const char *monthName(int, int month) const override {
    return month >= 1 && month <= 12 ? kMonthNames[month - 1] : "";
  }

  int daysInMonth(int year, int month) const override {
    static const int days[12] = {31, 28, 31, 30, 31, 30,
                                 31, 31, 30, 31, 30, 31};

    if (month < 1 || month > 12)
      return 0;
    if (month == 2 && isLeap(astronomicalYear(year)))
      return 29;

    return days[month - 1];
  }

  std::optional<long long> toJdn(const SimpleDate &date) const override {
    if (date.year == 0)
      return std::nullopt;

    const long long y = astronomicalYear(date.year);
    if (y < -4700)
      return std::nullopt;

    const long long m = date.month == 0 ? 1 : date.month;
    const long long d = date.day == 0 ? 1 : date.day;
    const long long a = (14 - m) / 12;
    const long long yy = y + 4800 - a;
    const long long mm = m + 12 * a - 3;

    return d + (153 * mm + 2) / 5 + 365 * yy + yy / 4 + offset(yy);
  }

  std::optional<SimpleDate> fromJdn(long long jdn) const override {
    long long centuries = 0;
    long long c = 0;
    split(jdn, centuries, c);
    if (c < 0)
      return std::nullopt;

    const long long d = (4 * c + 3) / 1461;
    const long long e = c - 1461 * d / 4;
    const long long m = (5 * e + 2) / 153;
    const long long year = 100 * centuries + d - 4800 + m / 10;
    if (year < -4700)
      return std::nullopt;

    SimpleDate date;
    date.year = static_cast<int>(year <= 0 ? year - 1 : year);
    date.month = static_cast<int>(m + 3 - 12 * (m / 10));
    date.day = static_cast<int>(e - (153 * m + 2) / 5 + 1);

    return date;
  }

protected:
  // The only three things Gregorin and Julian disagree on
  virtual bool isLeap(int year) const = 0;
  virtual long long offset(long long shiftedYear) const = 0;
  virtual void split(long long jdn, long long &centuries,
                     long long &daysLeft) const = 0;
};

class GregorianCalendar : public RomanCalendar {
public:
  bool needsLabel(bool) const override { return false; }

protected:
  bool isLeap(int year) const override {
    return (year % 4 == 0 && year % 100 != 0) || year % 400 == 0;
  }

  long long offset(long long yy) const override {
    return -yy / 100 + yy / 400 - 32045;
  }

  void split(long long jdn, long long &centuries,
             long long &daysLeft) const override {
    const long long a = jdn + 32044;
    if (a < 0) {
      daysLeft = -1;
      return;
    }
    centuries = (4 * a + 3) / 146097;
    daysLeft = a - 146097 * centuries / 4;
  }
};

class JulianCalendar : public RomanCalendar {
protected:
  bool isLeap(int year) const override { return year % 4 == 0; }

  long long offset(long long) const override { return -32083; }

  void split(long long jdn, long long &centuries,
             long long &daysLeft) const override {
    centuries = 0;
    daysLeft = jdn + 32082;
  }
};

class SwedishCalendar : public JulianCalendar {
public:
  int daysInMonth(int year, int month) const override {
    if (month == 2 && year == 1700) return 28;
    if (month == 2 && year == 1712) return 30;

    return JulianCalendar::daysInMonth(year, month);
  }
  
  std::optional<long long> toJdn(const SimpleDate& date) const override {
    const auto jdn = JulianCalendar::toJdn(date);
    if (jdn && oneDayAhead(date)) return *jdn - 1;

    return jdn;
  }

  std::optional<SimpleDate> fromJdn(long long jdn) const override {
    const long long first = *toJdn({ 1700, 3, 1 });
    const long long leapDay = *toJdn({ 1712, 2, 30 });
    if (jdn == leapDay) return SimpleDate{ 1712, 2, 30 };
    if (jdn >= first && jdn < leapDay) return JulianCalendar::fromJdn(jdn + 1);

    return JulianCalendar::fromJdn(jdn);
  }

private:
  static bool oneDayAhead(const SimpleDate& d) {  // 1 March 1700 to 30 February 1712
    if (d.year == 1700) return d.month >= 3;
    if (d.year == 1712) return d.month == 1 || d.month == 2;

    return d.year > 1700 && d.year < 1712;
  }
};

class HebrewCalendar : public Calendar {
public:
  bool hasYearsBeforeOne() const override { return false; }
  bool needsLabel(bool bareYear) const override { return bareYear; }  // "AM" already says Hebrew
  std::string yearText(int year, bool yearOnly) const override {
    if (year < 1) return Calendar::yearText(year, yearOnly);
    const std::string y = std::to_string(year);

    return yearOnly ? "AM " + y : y + " AM";
  }
  int monthsInYear(int) const override { return 13; }
  const char *monthName(int year, int month) const override {
    return hebrewMonthName(year, month);
  }
  int daysInMonth(int year, int month) const override {
    return hebrewDaysInMonth(year, month);
  }
  std::optional<long long> toJdn(const SimpleDate &d) const override {
    return hebrewToJdn(d.year, d.month, d.day);
  }
  std::optional<SimpleDate> fromJdn(long long jdn) const override {
    return hebrewFromJdn(jdn);
  }
};

class FrenchRepublicanCalendar : public Calendar {
public:
  int monthsInYear(int) const override {
    return 13;
  } // month 13 is the extra days
  bool hasYearsBeforeOne() const override { return false; }

  const char *monthName(int, int month) const override {
    static const char *const names[13] = {
        "Vendémiaire", "Brumaire",  "Frimaire",          "Nivôse",   "Pluviôse",
        "Ventôse",     "Germinal",  "Floréal",           "Prairial", "Messidor",
        "Thermidor",   "Fructidor", "Complementary days"};

    return month >= 1 && month <= 13 ? names[month - 1] : "";
  }

  int daysInMonth(int year, int month) const override {
    if (month < 1 || month > 13)
      return 0;
    if (month < 13)
      return 30;
    return year % 4 == 3 ? 6 : 5;
  }

  std::optional<long long> toJdn(const SimpleDate &date) const override {
    if (date.year < 1)
      return std::nullopt;
    const long long y = date.year;
    const long long m = date.month == 0 ? 1 : date.month;
    const long long d = date.day == 0 ? 1 : date.day;
    return kEpoch + 365 * (y - 1) + y / 4 + 30 * (m - 1) + d - 1;
  }

  std::optional<SimpleDate> fromJdn(long long jdn) const override {
    if (jdn < kEpoch)
      return std::nullopt;
    int year = static_cast<int>((jdn - kEpoch) / 366) + 1; // never too high
    while (*toJdn({year + 1, 1, 1}) <= jdn)
      ++year;
    const int day = static_cast<int>(jdn - *toJdn({year, 1, 1})); // from 0
    return SimpleDate{year, day / 30 + 1, day % 30 + 1};
  }

private:
  static constexpr long long kEpoch = 2375840; // 22 September 1792
};

class PersianCalendar : public Calendar {
public:
  int monthsInYear(int) const override { return 12; }
  bool hasYearsBeforeOne() const override { return false; }

  const char* monthName(int, int month) const override {
    static const char* const names[12] = {
      "Farvardin", "Ordibehesht", "Khordad", "Tir", "Mordad", "Shahrivar",
			"Mehr", "Aban", "Azar", "Dey", "Bahman", "Esfand"
    };
    return month >= 1 && month <= 12 ? names[month - 1] : "";
  }

  int daysInMonth(int year, int month) const override {
    if (month < 1 || month > 12) return 0;
    if (month <= 6) return 31;
    if (month <= 11) return 30;

    return leapYears(year) > leapYears(year - 1) ? 30 : 29;
  }

  std::optional<long long> toJdn(const SimpleDate& date) const override {
    if (date.year < 1) return std::nullopt;
    const long long y = date.year;
    const long long m = date.month == 0 ? 1 : date.month;
    const long long d = date.day == 0 ? 1 : date.day;
    const long long beforeMonth = m <= 7 ? 31 * (m - 1) : 30 * (m - 1) + 6;

    return kEpoch + 365 * (y - 1) + leapYears(y - 1) + beforeMonth + d - 1;
  }

  std::optional<SimpleDate> fromJdn(long long jdn) const override {
    if (jdn < kEpoch) return std::nullopt;
    int year = static_cast<int>((jdn - kEpoch) / 366) + 1;
    while (*toJdn({ year + 1, 1, 1 }) <= jdn) ++year;
    const int day = static_cast<int>(jdn - *toJdn({ year, 1, 1 }));  // from 0
    if (day < 186) return SimpleDate{ year, day / 31 + 1, day % 31 + 1 };

    return SimpleDate{ year, (day - 186) / 30 + 7, (day - 186) % 30 + 1 };
  }

private:
  static constexpr long long kEpoch = 1948320;

  // Leap years in years 1..year: 8 in every 33
  static long long leapYears(long long year) {
    long long count = year / 33 * 8;
    for (int leap : { 1, 5, 9, 13, 17, 22, 26, 30 })
      if (leap <= year % 33) ++count;

    return count;
  }
};

class IslamicCalendar : public Calendar {
public:
  int monthsInYear(int) const override { return 12; }
  bool hasYearsBeforeOne() const override { return false; }

  const char *monthName(int, int month) const override {
    static const char *const names[12] = {
        "Muharram",        "Safar",           "Rabi al-Awwal", "Rabi al-Thani",
        "Jumada al-Awwal", "Jumada al-Thani", "Rajab",         "Shaban",
        "Ramadan",         "Shawwal",         "Dhu al-Qadah",  "Dhu al-Hijjah"};
    return month >= 1 && month <= 12 ? names[month - 1] : "";
  }

  int daysInMonth(int year, int month) const override {
    if (month < 1 || month > 12)
      return 0;
    if (month == 12 && (14 + 11LL * year) % 30 < 11)
      return 30; // leap year
    return month % 2 == 1 ? 30 : 29;
  }

  std::optional<long long> toJdn(const SimpleDate &date) const override {
    if (date.year < 1)
      return std::nullopt;
    const long long y = date.year;
    const long long m = date.month == 0 ? 1 : date.month;
    const long long d = date.day == 0 ? 1 : date.day;
    return d + (59 * (m - 1) + 1) / 2 + 354 * (y - 1) + (3 + 11 * y) / 30 +
           kEpoch - 1;
  }

  std::optional<SimpleDate> fromJdn(long long jdn) const override {
    if (jdn < kEpoch)
      return std::nullopt;
    SimpleDate date;
    date.year = static_cast<int>((30 * (jdn - kEpoch) + 10646) /
                                 10631); // 10631 days in 30 years
    long long left = jdn - *toJdn({date.year, 1, 1}) + 1;
    date.month = 1;
    while (left > daysInMonth(date.year, date.month)) {
      left -= daysInMonth(date.year, date.month);
      ++date.month;
    }
    date.day = static_cast<int>(left);
    return date;
  }

private:
  static constexpr long long kEpoch = 1948440; // 16 July 622 (Julian)
};
} // namespace

bool isGregorian(const std::string& name) {
  return name.empty() || name == "Gregorian";
}

const Calendar *calendarFor(const std::string &name) {
  static const GregorianCalendar gregorian;
  static const JulianCalendar julian;
  static const HebrewCalendar hebrew;
  static const IslamicCalendar islamic;
  static const FrenchRepublicanCalendar frenchRepublican;
  static const PersianCalendar persian;
  static const SwedishCalendar swedish;

  if (isGregorian(name))
    return &gregorian;
  if (name == "Julian")
    return &julian;
  if (name == "Hebrew")
    return &hebrew;
  if (name == "Islamic")
    return &islamic;
  if (name == "French Republican")
    return &frenchRepublican;
  if (name == "Persian") 
    return &persian;
  if (name == "Swedish")
    return &swedish;

  return nullptr;
}

const std::vector<const char *> &calendarNames() {
  static const std::vector<const char *> names = {
      "Gregorian", "Julian",  "Hebrew", "French Republican",
      "Persian",   "Islamic", "Swedish"};
  return names;
}

std::optional<long long> julianDayNumber(const SimpleDate &date,
                                         const std::string &calendar) {
  const Calendar *c = calendarFor(calendar);
  if (!c)
    return std::nullopt;
  return c->toJdn(date);
}

std::optional<SimpleDate> fromJulianDayNumber(long long jdn,
                                              const std::string &calendar) {
  const Calendar *c = calendarFor(calendar);
  if (!c)
    return std::nullopt;
  return c->fromJdn(jdn);
}
} // namespace cal
