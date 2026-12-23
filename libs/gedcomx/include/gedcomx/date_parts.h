#pragma once

#include <optional>
#include <string>

#include "calendar/simple_date.h"
#include "calendar/calendar.h"

#include "gedcomx/fact.h" // for Date

namespace gedcomx {
enum class DateKind { Regular, Before, After, About, Range, Span, TextOnly };

using cal::SimpleDate;
using cal::julianDayNumber;
using cal::fromJulianDayNumber;

// What the Date editor edits; Date is what gets stored.
struct DateParts {
  DateKind kind = DateKind::Regular;
  std::string
      calendar;        // "" or "Gregorian" = Gregorian; "Julian", "Hebrew", ...
  std::string quality; // "", "estimated", "calculated"
  SimpleDate start;
  SimpleDate stop;  // Range and Span only
  std::string text; // TextOnly: the words as written
};

// "" = fine, otherwise a sentence the editor can show
std::string validateDateParts(const DateParts &parts);

enum class CalendarChange { Relabeled, Converted, Widened, OutOfRange };

struct CalendarConversion {
  DateParts parts;
  CalendarChange change = CalendarChange::Relabeled;
};

CalendarConversion convertCalendar(const DateParts &parts,
                                   const std::string &calendar);

std::string displayText(const DateParts &parts);
std::string formalDate(const DateParts &parts);

Date toDate(const DateParts &parts);
DateParts fromDate(const Date &date);
} // namespace gedcomx
