#pragma once

#include <optional>
#include <string>
#include <vector>

#include "calendar/simple_date.h"

namespace cal {
class Calendar {
public:
  virtual ~Calendar() = default;

  virtual int monthsInYear(int year) const = 0;
  virtual const char *monthName(int year,
                                int month) const = 0;     // "" if no such month
  virtual int daysInMonth(int year, int month) const = 0; // 0 is no such month
  virtual std::optional<long long> toJdn(const SimpleDate &date) const = 0;
  virtual std::optional<SimpleDate> fromJdn(long long jdn) const = 0;
  virtual bool hasYearsBeforeOne() const { return true; }
  virtual std::string yearText(int year, bool yearOnly) const;
  virtual bool needsLabel(bool bareYear) const { return true; }
};
// An empty naem means Gregorian
bool isGregorian(const std::string& name);

// "" means Gregorian. nullptr for a claendar with no class yet.
const Calendar *calendarFor(const std::string &name);

// Julian Day Number of the day (missing month/day count as 1). Only Gregorian
// and Julian so far; nullopt for anything else, or when there is no year.
std::optional<long long> julianDayNumber(const SimpleDate &date,
                                         const std::string &calendar);
// nullopt for other calendars, and for days the calenar cannot express
std::optional<SimpleDate> fromJulianDayNumber(long long jdn,
                                              const std::string &calendar);

// Every calendar the editor offers, Gregorian first. Some have no class yet.
const std::vector<const char *> &calendarNames();
} // namespace cal
