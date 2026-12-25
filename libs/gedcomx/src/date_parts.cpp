#include <algorithm>
#include <cctype>
#include <cstdlib>

#include "gedcomx/date_parts.h"

#include "calendar/calendar.h"
#include "calendar/hebrew_calendar.h"

namespace gedcomx {
using cal::isGregorian;

namespace {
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
  const cal::Calendar* c = cal::calendarFor(calendar);
  if (!c) c = cal::calendarFor("");  // unknown calendar in an imported file
  std::string s;
  if (d.day != 0) s += std::to_string(d.day) + " ";
  if (d.month != 0) {
    const std::string name = c->monthName(d.year, d.month);
    s += name.empty() ? "month " + std::to_string(d.month) : name;
    s += " ";
  }

  return s + c->yearText(d.year, d.month == 0 && d.day == 0);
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


} // namespace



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

  const cal::Calendar* c = cal::calendarFor(parts.calendar);
  if (!c || c->needsLabel(bareYear))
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
