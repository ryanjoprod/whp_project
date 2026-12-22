# WHP Program

A desktop genealogy visualizer written in modern C++. It reads and writes [GEDCOM X](https://github.com/FamilySearch/gedcomx) JSON, stores everything in a local SQLite database, and draws people and relationships as an interactive graph or a family tree.

WHP Program is also a learning project: a place to practice clean architecture, CMake, a database layer and immediate-mode graphics in one real application.

**Status:** version 0.1.0, first release. Windows (64-bit) is the supported and packaged platform. The code also builds, passes its tests and runs on Arch Linux (tried under WSL 2). The database layout (schema v9) is frozen, and projects made with this version will be migrated forward by later versions.

## Features

- **Graph and tree views.** A force-directed graph, or a generational tree (ancestors above, descendants below, couples side by side). The choice is remembered per project.
- **Gramps-style editors** for people, relationships, events, places, sources and citations, including a date editor that handles ranges, "about", "before/after" and several calendars.
- **GEDCOM X import and export** per source, with the original files copied into the project.
- **Projects.** A project is a folder holding a `.whproj` settings file, a SQLite `.db` (the authoritative data) and a `sources/` folder. File -> Back Up Project makes a timestamped copy that is itself an openable project.
- **Large datasets.** Only a depth-limited neighborhood around a chosen person is shown at once.
- **Local only.** No account, no network access, no telemetry.

## Building

This part covers Windows. For Linux see [Linux](#linux) below.

Requirements:

- Windows 10 or later, 64-bit
- Visual Studio with the "Desktop development with C++" workload (MSVC, CMake 3.28 or newer, Ninja and vcpkg are included)
- The `VCPKG_ROOT` environment variable pointing at a vcpkg install (Visual Studio's own developer prompts set it for you)

Dependencies (SDL3, Dear ImGui, SQLite, nlohmann-json, doctest) are declared in `vcpkg.json` and installed automatically on the first configure.

In Visual Studio, open the folder, choose the `windows-release` (or `windows-debug`) configuration, then Project -> Configure Cache and Build All.

From a terminal, use the **x64 Native Tools Command Prompt for VS**:

```
cmake --preset windows-release
cmake --build out/build/windows-release
```

The program is `out/build/windows-release/src/app/app.exe`.

### Tests

```
ctest --test-dir out/build/windows-release
```

### Packaging

```
cmake --install out/build/windows-release --prefix out/install
cd out/build/windows-release
cpack
```

This produces `WHP-Program-<version>-win64.zip`: the exe, its DLLs and the Visual C++ runtime. Unzip anywhere and run `app.exe`. More detail and the problems to watch for are in [docs/04-dev-notes-and-pitfalls.md](docs/04-dev-notes-and-pitfalls.md).

### Linux

The Linux build has been tried on Arch Linux (under WSL 2, with both the X11 and Wayland video drivers). It does not use vcpkg: dependencies come from the system's packages, except Dear ImGui (see below).

Requirements:

- CMake 3.28 or newer, Ninja, git and a C++20 compiler (GCC has been tried)
- SDL3, SQLite, nlohmann-json and doctest from your package manager
- `zenity` or an XDG desktop portal, for the file dialogs
- Network access on the first configure, because CMake downloads Dear ImGui

On Arch:

```
sudo pacman -S --needed base-devel git cmake ninja sdl3 sqlite nlohmann-json doctest zenity mesa
```

Then:

```
cmake --preset linux-debug
cmake --build out/build/linux-debug
ctest --test-dir out/build/linux-debug
```

The program is `out/build/linux-debug/src/app/app`. Other distributions need the same libraries under their own package names; only Arch has been tried. For an optimized build, use the `linux-release` preset. There is no Linux package yet.

Where each library comes from is decided in `cmake/sqlite.cmake` and `cmake/imgui.cmake`: vcpkg on Windows, the system on Linux. Dear ImGui has no system package to rely on, so on Linux `cmake/imgui.cmake` fetches it from GitHub at a fixed tag and builds the SDL3 and SDL renderer backends itself. Keep that `GIT_TAG` equal to the ImGui version vcpkg installs on Windows. The Windows build is pinned by `vcpkg.json`, but the Linux libraries (SDL3, SQLite and the rest) update with your distribution, so run the tests again after large system upgrades.

## Where files are stored

- Project data: in the project folder you pick (`.whproj`, `.db`, `sources/`, per-project physics settings).
- Per-user files (log, window position, ImGui layout): `%APPDATA%\WHP\WHP Program\` on Windows, `~/.local/share/WHP/WHP Program/` on Linux.

## Project layout

```
cmake          Per-platform choice of where SQLite and Dear ImGui come from (vcpkg on Windows, system packages on Linux)
libs/gedcomx   GEDCOM X data model, JSON parsing/serialization, date and place logic, tree layout (no UI, no database)
libs/storage   SQLite persistence behind a pimpl-wrapped Database class, schema and migrations
src/app        The SDL3 + ImGui application: window, canvas, editors, project handling, logging
tests          doctest unit tests for all of the above
docs           Design notes (see below)
```

`gedcomx` has no dependency on `storage` or the UI, and `storage` hides SQLite from everything above it.

## Documentation

- [Schema overview](docs/01-schema-overview.md)
- [Design decisions and why](docs/02-design-decisions.md)
- [Import / export rules](docs/03-import-export-rules.md)
- [Dev notes and pitfalls](docs/04-dev-notes-and-pitfalls.md)
- [Schema versions and migrations](docs/05-migrations.md)

## Third-party software

| Library | License |
|---|---|
| [SDL3](https://libsdl.org) | zlib |
| [Dear ImGui](https://github.com/ocornut/imgui) | MIT |
| [SQLite](https://sqlite.org) | Public domain |
| [nlohmann/json](https://github.com/nlohmann/json) | MIT |
| [doctest](https://github.com/doctest/doctest) (tests only) | MIT |

## License

No license has been chosen for WHP Program itself yet.
