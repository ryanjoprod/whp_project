#pragma once

#include <string>

#include "gedcomx/date_parts.h"

// What only the Date editor does with a date (issue #47). The stored format is in gedcomx.
namespace whp {
  // "" = fine, otherwise a sentence the editor can show
  std::string validateDateParts(const gedcomx::DateParts& parts);

  enum class CalendarChange { Relabeled, Converted, Widened, OutOfRange };

  struct CalendarConversion {
    gedcomx::DateParts parts;
    CalendarChange change = CalendarChange::Relabeled;
  };

  CalendarConversion convertCalendar(const gedcomx::DateParts& parts, const std::string& calendar);
}
