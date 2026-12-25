#pragma once

namespace cal {
  // 0 means "not given". A negative year is BC.
  struct SimpleDate {
    int year = 0;
    int month = 0;
    int day = 0;
  };

  // True when nothing at all is given.
  inline bool isEmptySimple(const SimpleDate& d) {
    return d.year == 0 && d.month == 0 && d.day == 0;
  }
}
