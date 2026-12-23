add_library(calendar STATIC
  src/calendar.cpp
	src/hebrew_calendar.cpp
)

target_include_directories(calendar PUBLIC include)
