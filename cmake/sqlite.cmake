# One name for SQLite, whatever provides it on this platform
add_library(whp_sqlite3 INTERFACE)

if (WIN32)
	find_package(unofficial-sqlite3 CONFIG REQUIRED)  #vcpkg
	target_link_libraries(whp_sqlite3 INTERFACE unofficial::sqlite3::sqlite3)
else()
	find_package(SQLite3 REQUIRED)  # system package
	if (TARGET SQLite3::SQLite3)  # CMake 4.3 and newer
		target_link_libraries(whp_sqlite3 INTERFACE SQLite3::SQLite3)
	else()
		target_link_libraries(whp_sqlite3 INTERFACE SQLite::SQLite3)
	endif()
endif()