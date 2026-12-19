add_library(storage STATIC
	src/database.cpp
	src/migrations.cpp
)

target_include_directories(storage PUBLIC include)

target_link_libraries(storage
	PUBLIC gedcomx
	PRIVATE whp_sqlite3
)