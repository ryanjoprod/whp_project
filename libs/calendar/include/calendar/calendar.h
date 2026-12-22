#pragma once

#include <optional>
#include <string>

#include "calendar/simple_date.h"

namespace cal {
  class Calendar {
  public:
    virtual ~Calendar() = default;

    virtual int monthsInYear(int year) const = 0;
    virtual const char* monthName(int year, int month) const = 0;  // "" if no such month
    virtual int daysInMonth(int year, int month) const = 0;  // 0 is no such month
    virtual std::optional<long long> toJdn(const SimpleDate& date) const = 0;
    virtual std::optional<SimpleDate> fromJdn(long long jdn) const = 0;
  };

  // "" means Gregorian. nullptr for a claendar with no class yet.
  const Calendar* calendarFor(const std::string& name);
}
