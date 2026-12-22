find_package(nlohmann_json CONFIG REQUIRED)

add_library(gedcomx STATIC
	src/gedcomx.cpp
	src/parser.cpp
	src/parent_child.cpp
	src/date_parts.cpp
	src/place_logic.cpp
	src/tree_layout.cpp
	src/type_choices.cpp
	src/hebrew_calendar.cpp
)

target_include_directories(gedcomx PUBLIC include)
target_link_libraries(gedcomx PUBLIC calendar nlohmann_json::nlohmann_json)
