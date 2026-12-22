#pragma once

namespace cal {
  // 0 means "not given". A negative year is BC.
  struct SimpleDate {
    int year = 0;
    int month = 0;
    int day = 0;
  };
}
