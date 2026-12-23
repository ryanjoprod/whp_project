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
};

// "" means Gregorian. nullptr for a claendar with no class yet.
const Calendar *calendarFor(const std::string &name);
// Every calendar the editor offers, Gregorian first. Some have no class yet.
const std::vector<const char *> &calendarNames();
} // namespace cal
