#include <algorithm>
#include <cctype>
#include <cstdlib>

#include "gedcomx/date_parts.h"

#include "calendar/calendar.h"
#include "calendar/hebrew_calendar.h"

namespace gedcomx {
namespace {
bool isGregorian(const std::string &calendar) {
  return calendar.empty() || calendar == "Gregorian";
}

bool isHebrew(const std::string &calendar) { return calendar == "Hebrew"; }

bool isEmptySimple(const SimpleDate &d) {
  return d.year == 0 && d.month == 0 && d.day == 0;
}

std::string pad(int value, int width) {
  std::string s = std::to_string(value);
  while ((int)s.size() < width)
    s = "0" + s;
  return s;
}

std::string formalOne(const SimpleDate &d) {
  std::string s = d.year < 0 ? "-" : "+";
  s += pad(std::abs(d.year), 4);
  if (d.month != 0) {
    s += "-" + pad(d.month, 2);
    if (d.day != 0)
      s += "-" + pad(d.day, 2);
  }
  return s;
}

std::string textOne(const SimpleDate &d, const std::string &calendar) {
  const bool hebrew = isHebrew(calendar) && d.year > 0;
  const bool yearOnly = d.month == 0 && d.day == 0;
  std::string s;
  if (hebrew && yearOnly)
    s += "AM ";
  if (d.day != 0)
    s += std::to_string(d.day) + " ";
  if (d.month != 0) {
    const cal::Calendar *c = cal::calendarFor(calendar);
    if (!c)
      c = cal::calendarFor("");
    const std::string name = c->monthName(d.year, d.month);
    s += name.empty() ? "month " + std::to_string(d.month) : name;
    s += " ";
  }
  s += std::to_string(std::abs(d.year));
  if (hebrew && !yearOnly)
    s += " AM";
  if (d.year < 0)
    s += " BC";
  return s;
}

// "+1900-05-05" / "-0044-03" / "+1900T12:00" -> SimpleDate. A time part is
// ignored.
bool parseOne(const std::string &s, SimpleDate &out) {
  size_t i = 0;
  if (s.empty() || (s[0] != '+' && s[0] != '-'))
    return false;
  const bool negative = s[i++] == '-';

  auto number = [&](int &value) {
    const size_t begin = i;
    int v = 0;
    while (i < s.size() && std::isdigit((unsigned char)s[i])) {
      v = v * 10 + (s[i] - '0');
      if (v > 100000)
        return false;
      ++i;
    }
    if (i == begin)
      return false;
    value = v;
    return true;
  };

  int year = 0;
  if (!number(year) || year == 0)
    return false;

  SimpleDate d;
  d.year = negative ? -year : year;
  if (i < s.size() && s[i] == '-') {
    ++i;
    if (!number(d.month))
      return false;
    if (i < s.size() && s[i] == '-') {
      ++i;
      if (!number(d.day))
        return false;
    }
  }
  if (i < s.size() && s[i] != 'T')
    return false; // anything else is not a date we understand

  out = d;
  return true;
}

// Range and Span both store "X/Y"; the text we generate tells them apart
bool saysFrom(const std::string &original) {
  std::string s = original;
  for (const char *prefix : {"estimated ", "calculated "}) {
    const std::string p = prefix;
    if (s.compare(0, p.size(), p) == 0) {
      s.erase(0, p.size());
      break;
    }
  }
  return s.compare(0, 5, "from ") == 0;
}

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

  if (isHebrew(calendar)) {
    if (d.year < 1)
      return label + ": Hebrew years start at 1.";
    if (d.month > 13)
      return label + ": the month must be 1 to 13";
    if (d.month != 0 && cal::hebrewDaysInMonth(d.year, d.month) == 0)
      return label + ": " + cal::hebrewMonthName(d.year, d.month) +
             " exists only in a leap year, and " + std::to_string(d.year) +
             " is not one.";
    if (d.month != 0 && d.day > cal::hebrewDaysInMonth(d.year, d.month))
      return label + ": " + cal::hebrewMonthName(d.year, d.month) +
             " has only " +
             std::to_string(cal::hebrewDaysInMonth(d.year, d.month)) +
             " days that year.";
    return "";
  }

  if (const cal::Calendar *c = cal::calendarFor(calendar)) {
    if (d.year < 1 && !c->hasYearsBeforeOne())
      return label + ": " + calendar + " years start at 1.";
    if (d.month > c->monthsInYear(d.year))
      return label + ": the month must be 1 to 12.";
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
} // namespace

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

std::optional<long long> julianDayNumber(const SimpleDate &date,
                                         const std::string &calendar) {
  if (date.year == 0)
    return std::nullopt;

  const cal::Calendar *c = cal::calendarFor(calendar);
  if (!c)
    return std::nullopt;

  return c->toJdn(date);
}

std::optional<SimpleDate> fromJulianDayNumber(long long jdn,
                                              const std::string &calendar) {
  const cal::Calendar *c = cal::calendarFor(calendar);
  if (!c)
    return std::nullopt;

  return c->fromJdn(jdn);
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

std::string displayText(const DateParts &parts) {
  if (parts.kind == DateKind::TextOnly)
    return parts.text;
  if (isEmptySimple(parts.start))
    return "";

  std::string s;
  if (parts.quality == "estimated")
    s = "estimated ";
  else if (parts.quality == "calculated")
    s = "calculated ";

  switch (parts.kind) {
  case DateKind::Before:
    s += "before " + textOne(parts.start, parts.calendar);
    break;
  case DateKind::After:
    s += "after " + textOne(parts.start, parts.calendar);
    break;
  case DateKind::About:
    s += "about " + textOne(parts.start, parts.calendar);
    break;
  case DateKind::Range:
    s += "between " + textOne(parts.start, parts.calendar) + " and " +
         textOne(parts.stop, parts.calendar);
    break;
  case DateKind::Span:
    s += "from " + textOne(parts.start, parts.calendar) + " to " +
         textOne(parts.stop, parts.calendar);
    break;
  default:
    s += textOne(parts.start, parts.calendar);
    break;
  }

  const auto yearOnly = [](const SimpleDate &d) {
    return d.month == 0 && d.day == 0;
  };
  const bool isRange =
      parts.kind == DateKind::Range || parts.kind == DateKind::Span;
  const bool bareYear =
      yearOnly(parts.start) || (isRange && yearOnly(parts.stop));

  // AM already says "Hebrew" on a full date; a bare year keeps the label
  if (!isGregorian(parts.calendar) && !(isHebrew(parts.calendar) && !bareYear))
    s += " (" + parts.calendar + ")";
  return s;
}

std::string formalDate(const DateParts &parts) {
  if (parts.kind == DateKind::TextOnly || isEmptySimple(parts.start))
    return "";

  switch (parts.kind) {
  case DateKind::Before:
    return "/" + formalOne(parts.start);
  case DateKind::After:
    return formalOne(parts.start) + "/";
  case DateKind::About:
    return "A" + formalOne(parts.start);
  case DateKind::Range:
  case DateKind::Span:
    return formalOne(parts.start) + "/" + formalOne(parts.stop);
  default:
    return formalOne(parts.start);
  }
}

Date toDate(const DateParts &parts) {
  Date d;
  if (parts.kind == DateKind::TextOnly) {
    if (parts.text.empty())
      return d;
    d.original = parts.text;
    d.calendar = isGregorian(parts.calendar) ? "" : parts.calendar;
    d.quality = parts.quality;
    return d; // no formal date and no sort value: the words are all we know
  }
  if (isEmptySimple(parts.start))
    return d;

  d.calendar = isGregorian(parts.calendar) ? "" : parts.calendar;
  d.quality = parts.quality;
  d.original = displayText(parts);
  d.formal = formalDate(parts);
  d.sortValue = julianDayNumber(parts.start, d.calendar);
  return d;
}

DateParts fromDate(const Date &date) {
  DateParts parts;
  parts.calendar = date.calendar;
  parts.quality = date.quality;

  auto textOnly = [&]() {
    parts.kind = DateKind::TextOnly;
    parts.text = date.original;
    parts.start = SimpleDate();
    parts.stop = SimpleDate();
    return parts;
  };

  if (date.formal.empty()) {
    if (date.original.empty())
      return parts; // an empty date
    return textOnly();
  }

  std::string formal = date.formal;
  bool about = false;
  if (formal[0] == 'A') {
    about = true;
    formal.erase(0, 1);
  }

  const size_t slash = formal.find('/');
  if (slash == std::string::npos) {
    SimpleDate d;
    if (!parseOne(formal, d))
      return textOnly();
    parts.kind = about ? DateKind::About : DateKind::Regular;
    parts.start = d;
    return parts;
  }

  if (about)
    return textOnly(); // "A" on a range is not something this editor writes

  const std::string left = formal.substr(0, slash);
  const std::string right = formal.substr(slash + 1);

  if (left.empty() && right.empty())
    return textOnly();
  if (left.empty()) {
    SimpleDate d;
    if (!parseOne(right, d))
      return textOnly();
    parts.kind = DateKind::Before;
    parts.start = d;
    return parts;
  }
  if (right.empty()) {
    SimpleDate d;
    if (!parseOne(left, d))
      return textOnly();
    parts.kind = DateKind::After;
    parts.start = d;
    return parts;
  }

  SimpleDate a, b;
  if (!parseOne(left, a) || !parseOne(right, b))
    return textOnly();
  parts.kind = saysFrom(date.original) ? DateKind::Span : DateKind::Range;
  parts.start = a;
  parts.stop = b;
  return parts;
}
} // namespace gedcomx
