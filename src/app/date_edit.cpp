#include <algorithm>

#include "date_edit.h"

#include "calendar/calendar.h"

namespace whp {
  using cal::fromJulianDayNumber;
  using cal::isGregorian;
  using cal::SimpleDate;
  using gedcomx::DateKind;
  using gedcomx::DateParts;

  namespace {
    std::string checkOne(const SimpleDate &d, const std::string &calendar,
                         const std::string &label) {
      if (d.year == 0)
        return label + ": " +
               ((d.month != 0 || d.day != 0) ? "a year is needed."
                                             : "enter a year.");
      if (d.month < 0)
        return label + ": the month cannot be negative.";
      if (d.day < 0)
        return label + ": the day cannot be negative.";
      if (d.day != 0 && d.month == 0)
        return label + ": a day needs a month.";

      if (const cal::Calendar *c = cal::calendarFor(calendar)) {
        if (d.year < 1 && !c->hasYearsBeforeOne())
          return label + ": " + calendar + " years start at 1.";
        if (d.month != 0 && c->daysInMonth(d.year, d.month) == 0)
          return label + ": " + c->monthName(d.year, d.month) + " exists only in a leap year, and " + std::to_string(d.year) + " is not one.";
        if (d.month > c->monthsInYear(d.year))
          return label + ": the month must be 1 to " +
                 std::to_string(c->monthsInYear(d.year)) + ".";
        if (d.month != 0 && d.day > c->daysInMonth(d.year, d.month))
          return label + ": " + c->monthName(d.year, d.month) + " has only " +
                 std::to_string(c->daysInMonth(d.year, d.month)) +
                 " day that year.";
      } else {
        if (d.month > 13)
          return label + ": the month must be 1 to 13.";
        if (d.day > 31)
          return label + ": the day must be 1 to 31.";
      }
      return "";
    }

    bool isPartial(const SimpleDate &d) { return (d.month == 0 || d.day == 0); }

    SimpleDate firstDayOf(SimpleDate d) {
      if (d.month == 0)
        d.month = 1;
      if (d.day == 0)
        d.day = 1;
      return d;
    }

    SimpleDate lastDayOf(SimpleDate d, const std::string &calendar) {
      const cal::Calendar *c = cal::calendarFor(calendar);
      if (d.month == 0)
        d.month = c->monthsInYear(d.year);
      if (d.day == 0)
        d.day = c->daysInMonth(d.year, d.month);
      return d;
    }

    std::optional<SimpleDate> convertDay(const SimpleDate &d,
                                         const std::string &from,
                                         const std::string &to) {
      const auto jdn = julianDayNumber(d, from);
      if (!jdn)
        return std::nullopt;
      return fromJulianDayNumber(*jdn, to);
    }

    bool before(const SimpleDate &a, const SimpleDate &b) {
      if (a.year != b.year)
        return a.year < b.year;
      const int am = std::max(a.month, 1), bm = std::max(b.month, 1);
      if (am != bm)
        return am < bm;
      return std::max(a.day, 1) < std::max(b.day, 1);
    }
  }  // namespace

  std::string validateDateParts(const DateParts &parts) {
    if (parts.kind == DateKind::TextOnly)
      return "";
    if (parts.kind == DateKind::Regular && isEmptySimple(parts.start))
      return "";

    std::string error = checkOne(
        parts.start, parts.calendar,
        parts.kind == DateKind::Range || parts.kind == DateKind::Span ? "Start"
                                                                      : "Date");
    if (!error.empty())
      return error;

    if (parts.kind == DateKind::Range || parts.kind == DateKind::Span) {
      error = checkOne(parts.stop, parts.calendar, "End");
      if (!error.empty())
        return error;
      if (before(parts.stop, parts.start))
        return "The end date is before the start date.";
    }
    return "";
  }

  CalendarConversion convertCalendar(const DateParts &parts,
                                     const std::string &calendar) {
    CalendarConversion result{parts, CalendarChange::Relabeled};
    result.parts.calendar = calendar;

    const bool same = parts.calendar == calendar ||
                      (isGregorian(parts.calendar) && isGregorian(calendar));
    if (same || !cal::calendarFor(parts.calendar) || !cal::calendarFor(calendar))
      return result;
    if (parts.kind == DateKind::TextOnly || isEmptySimple(parts.start))
      return result;
    if (!validateDateParts(parts).empty())
      return result;

    const bool twoDates =
        parts.kind == DateKind::Range || parts.kind == DateKind::Span;
    const bool widened =
        isPartial(parts.start) || (twoDates && isPartial(parts.stop));

    SimpleDate start = parts.start;
    SimpleDate stop = parts.stop;
    if (twoDates) {
      start = firstDayOf(start);
      stop = lastDayOf(stop, parts.calendar);
    } else if (parts.kind == DateKind::Regular && widened) {
      stop = lastDayOf(start, parts.calendar);
      start = firstDayOf(start);
      result.parts.kind = DateKind::Range;
    } else if (parts.kind == DateKind::After) {
      start = lastDayOf(start, parts.calendar);
    } else {
      start = firstDayOf(start);
    }
    const bool hasStop = result.parts.kind == DateKind::Range ||
                         result.parts.kind == DateKind::Span;

    const auto newStart = convertDay(start, parts.calendar, calendar);
    const auto newStop = hasStop ? convertDay(stop, parts.calendar, calendar)
                                 : std::optional<SimpleDate>(SimpleDate());
    if (!newStart || !newStop)
      return {parts, CalendarChange::OutOfRange};

    result.parts.start = *newStart;
    result.parts.stop = *newStop;
    result.change = widened ? CalendarChange::Widened : CalendarChange::Converted;

    return result;
  }
}
