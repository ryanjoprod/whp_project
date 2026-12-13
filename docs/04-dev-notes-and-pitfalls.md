# WHP Program - Dev Notes and Pitfalls

## The dominant bug class: SQL strings are not compiler-checked

Everything inside a SQL string compiles. Real bugs found so far, so check these first when a test says "SQL error":
- Table or column name typos (`source` vs `sources`, `person` vs `persons`, `date_origial`, `place_description` for `place_description_id`).
- Placeholder count not matching the column count, or binds in a different order than the column list.
- SELECT column order not matching the `columnText(s, n)` indexes. Use one shared column-list constant (`kDateColumns`, `kDocumentColumns`) for the SELECT.
- Missing spaces where string pieces are concatenated (`...FROM` glued to the previous word).
- An unclosed `(` in a subquery (`IN (SELECT ... WHERE x = ?` with no `)`) reports "near ;" at the END of the statement, far from the mistake.
- `ON CONFLICT(x)` naming a column that is not the key any more.
- Typos in `excluded.` (`exluded`).
- Wrong JSON key in a parser branch (`jurisdiction` vs `jurisdictions`): the branch silently reads nothing.
- SQLite does not validate `REFERENCES` target names at `CREATE TABLE` time; the error appears when a statement first touches the table.
- Forgetting `return` in a forwarder (C4716). Build with `/we4715 /we4716` (MSVC) or `-Werror=return-type` to make it an error.
- Forwarders on `Database::` need the `Database::` prefix or `impl_` is undefined; header and `.cpp` signatures must match.
- The SQL error message prints the statement: read it for the typo before anything else.
- A mistyped column TYPE (`INTEGT` for `INTEGER`) is accepted by SQLite: type names are free text and a name containing INT even gets integer behaviour, so nothing fails. The v10 equivalence test compares declared types between a fresh and an upgraded database and caught one. Migration SQL and `kSchemaSql` are written twice: keep them identical, and add every future step to the equivalence test's fixtures.
- An `UPDATE` whose `WHERE` reads the column it is writing sees its own earlier changes: the first version of `fillMissingChildOrder` (`... AND NOT EXISTS (SELECT 1 ... child_order IS NOT NULL)`) changed only 125 of 381 links, because once a parent's first child had a number the rest looked "already ordered". Choose the rows in a separate statement first (a temp table), then update. Try statements like this on a copy of real data and count the changed rows; `sqlite3_changes` must be read before the next statement.
- The order rows come back in is not the order they were stored: `ORDER BY row_key` is a hash order, and the app keeps the visible set in maps. If order matters, store it (`child_order`) instead of relying on load order.

## C++ pitfalls seen in this project

- `for (auto x : items)` COPIES; if the loop modifies `x`, the change is lost. Use `auto&` (or `const auto&` to read without copying).
- A constructor that throws never runs its destructor: release resources (the SQLite handle) in a catch block inside the constructor.
- Put only DECLARATIONS in headers; bodies that use `Impl` belong in the `.cpp` (a constructor body pasted into the header gave C2535).
- A second copy of a declaration, or a comparison turned around (`<` for `>`), compiles fine and fails only in a test; every guard needs a test for both directions.
- Names inside `namespace storage { }` in a shared header must be inside that namespace too.
- `storage::stripRowKeyPrefix(rowKey, sourceId)` is `substr(sourceId.size() + 1)`: it chops blindly, so only call it on a real row key. For an id that may already be local, check that it starts with `<sourceId>:` first.
- `strncpy_s(dest, text, sizeof(wrongThing) - 1)`: the count must be the DESTINATION buffer's size; use `_TRUNCATE` so long text can never trip the CRT's invalid-parameter handler.
- Never build the object you save from the form alone: start from the loaded copy (`workingPlace_`, `workingEvent_`, the existing fact) and overwrite only what the form edits, or fields the form does not show are lost.
- `(flags && SDL_WINDOW_MAXIMIZED)` compiles and is true whenever ANY flag is set; a bit test needs `&`. A bitwise test mistyped as `&&` shows up only as "always true", so log the raw value when a flag check misbehaves.
- A log line placed after `return` never runs. When a debug line does not appear, check that it is reachable before suspecting the logger.
- Save and load paths must come from one helper (`userDataFolder()`); one side keeping a relative path means the file is written but never read.
- A one-character typo in logic (`unit == 1` for `unit == i`, `/` for `-`) compiles and gives plausible but wrong output; layout and ordering logic gets unit tests that check exact positions, not just "it ran".
- A lambda that reads local variables needs a capture list (`[&]`). A comparator written `[]` compiled while it used none and failed with C3493/C2326 the moment it started reading `unitBirth`, `members` and `input`.
- A header declaration and its `.cpp` definition that differ only by a `&` or a `const` are two different functions. Both compile; the test, which calls the header's version, fails at link time with LNK2019 "unresolved external symbol". It happened with `makeTypeChoices`, `indexOfType` and `findBuiltIn`: compare the two signatures character by character first.
- A function DEFINED in a header needs `inline`. Without it every `.cpp` that includes the header gets its own copy and the link fails with LNK2005 "already defined in main.cpp.obj" (`lowered` in `window.h`).
- Code completion swaps similar names, and it all compiles: `eventRoleIndex_` for `eventTypeIndex_`, `GetItemRectMin` for `GetItemRectMax` (a suggestion list covering its own text box), `showDateEditor_` for `showCustomTypeList_` (a menu item opening the wrong window), `pendingCustomTypeSaves_` for `pendingCustomTypeDeletes_` (a consume function clearing the wrong queue), a plural category label for a singular name. After pasting a block, search the function for names that should appear exactly once, and let a second reader compare the files with the plan before the build.
- A copy-pasted block with only some names changed is the usual source of these. Give each list its own variable names (`typeChoices`, `roleChoices`, `typeLabel`, `roleLabel`) so a wrong one stands out.
- `std::max` takes two values. `std::max(a, b, c)` picks the `initializer_list` overload and fails with an error that says little (`std::max(baseRadius, textHeight * 0.5f, padY)` was meant to be `std::max(baseRadius, textHeight * 0.5f + padY)`). Add first, then take the max.
- `map[key]` on a missing key does not fail: it INSERTS a default value. A node box that was built but never `emplace`d into the map left every node with a size of 0 x 0 and the screen showed tiny white specks, with no error anywhere. When a lookup must find something, use `.at()` (throws) or `.find()` with a visible fallback, and check that every loop that builds a container ends by storing what it built.
- A `bool` or a count passed where a `float` is expected compiles silently. When a function has several parameters of the same type (`nodeHalfSize(float, bool, float, float, float, float)`), compare the call to the declaration argument by argument.
- Pure logic that must be tested (`fitRectToDisplays`) lives in its own `.cpp` with no SDL, ImGui or logger includes, and is added to both the `app` and `whp_tests` targets.

## Quick schema check

Extract the raw string from `schema.h`, feed it to `sqlite3` line by line with `sqlite3.complete_statement`, and then check `PRAGMA foreign_key_list` for every table: referenced table exists, referenced column is a PK/unique, FK column exists. The last run was clean: 47 tables, no bad references, every table has a PK.

## doctest

- No `&&`, `||` or stray `=` inside `CHECK`; build expected sets first.
- Guard `REQUIRE(v.size() ...)` before indexing.
- Remember a test that saves a child must save its parent source/person first (FK failures).
- A test that pins old behaviour (`CHECK_FALSE(sortValue.has_value())`) fails when the behaviour is changed on purpose. Rewrite it to say what is now true, and keep the part it was really about (there, that calendar and quality stay blank). When a change makes a value appear that was empty before, search the tests for "blank", "empty" and `has_value`.
- Helpers: `testutil::saveSource`, `saveSourceWithCitation`, `makeHebrewDate`, `checkHebrewDate`.

## ImGui

- Every `BeginTabItem` that returns true needs `EndTabItem`; every `PushID` needs `PopID` on all paths. "Missing PopID()" usually means one of those.
- `BeginMenu` returns true only while that menu is open, so a missing `EndMenu()` inside its braces runs fine until you hover the menu, then ImGui's assert aborts the debug build ("abort() has been called", nothing in the log). Same rule for every `if (BeginX(...))`: the matching `EndX()` goes inside the braces, after the items. A nested submenu needs its own `EndMenu()`.
- `BeginChild` always needs `EndChild`, even when it returns false. `BeginDisabled` and `EndDisabled` are paired around each widget they cover (the Children tab Up and Down buttons).
- A suggestion list under a text box must be a popup, not a plain `ImGui::Begin` window: an open modal blocks every other window, so a plain window would not be clickable inside a modal editor. Open it on `IsItemActivated()` (the frame the box gains focus), not on every frame the box is active, and give it `ImGuiWindowFlags_ChildWindow` so it does not take the keyboard from the box. Place it at `GetItemRectMax().y`; `Min` covers the box and swallows your clicks. When the box is hidden behind its own list, typing and clicking appear to do nothing.
- Request/response between `Window` and `App`: the Window sets a pending request, `App` consumes it, queries the DB and pushes results back (`setX`). Used for references, a person's events and a source's events.
- Owner enums so only the owning editor renders nested popups.
- Nested modals must be rendered INSIDE the parent popup's scope (Person editor -> Event Editor -> Citation Editor -> Date editor). When a button in one popup opens another, render the target BEFORE the opener in the frame (the Event Editor before the Add Existing Event picker) so the opener has closed by the time the target opens.
- Fixed-size tables inside `AlwaysAutoResize` popups (avoid `-FLT_MIN` widths); wrap each tab body in a fixed-size `BeginChild` so the popup does not resize per tab.
- `InputText` buffers must be char arrays; structs must be declared before first use.
- An open modal blocks input to every other ImGui window (see the main window note in the design decisions).
- ImGui remembers a window's position (popups are centered only on first use), so it never moves back when the main window shrinks. Clamp it yourself every frame (`Window::fitNextWindow`).
- The event-watch redraw is only for the OS resize drag. The main loop must call `App::renderFrame()` each iteration; if only the watcher draws, the UI lags by seconds and goes black when the watcher is off.
- Never call `SDL_RenderPresent` or `ImGui::NewFrame` from a window-event handler unless the redraw guard (`allowLiveRedraw_`) says the loop is between frames.

## Canvas, camera and reloads

- `App::loadNeighborhood` ends by asking the window to refit the camera, so any reload throws away the user's zoom and pan. It takes a `refit` flag (default true, declared in `app.h` only). Reloads after an edit, a relationship save or a delete pass `false`; open file, re-root, project open and depth changes keep refitting because they change what is shown.
- `Go to Person` glides the camera to the person when they are drawn in the current view and does NOT re-root (decision 41). Only a person that nobody draws (beyond the depth, or in another source layer) re-roots: that replaces the whole visible set, so the old camera position points at nothing. It keeps the zoom and recenters on the root (`Window::requestCenterOnRoot()`, handled in `renderCanvas` after the layout has run). If the root has no position yet, the normal refit still happens. In Graph mode new nodes start near the origin and settle, so centering is approximate; Tree mode is exact.
- The stats overlay (View, Layer, People, Relationships, Sources, then the line-style legend) is drawn straight onto the canvas draw list at the end of `renderCanvas`, on a rounded panel (decision 42). People and Relationships are the visible counts; Sources is every source in the project. The Layer text comes from `viewMode_` and `viewModeSourceId_`. Order matters in a draw list: measure first, draw the panel rectangle, then the text, or the rectangle covers the text. If the panel and the text drift apart after an edit, a spacing number was changed in only one of the two passes: they must use the same constants.
- A new default argument lives only in the header declaration; repeating it in the `.cpp` is an error, and leaving the new parameter out of the `.cpp` is another LNK2019. A missing comma between arguments (`neighborhoodDepth_ false`) is a plain compile error, but code completion makes it easy to miss.
- Node shape (issue #4): everything that used `nodeRadius` as a circle goes through the per-frame `NodeBox` map in `renderCanvas` (`halfOf(id)`). Sizes are in screen pixels because ImGui text does not scale with the zoom. If a node looks wrong or an arrow stops short, check `halfOf` before anything else. Geometry lives in `src/app/node_shape` (pure, tested); the property test `The edge distance always lands on the outline` checks `nodeEdgeDistance` against `insideNode` at many angles.
- Dragging a node must remember where inside it was grabbed (`dragGrabOffset_`, world units) and add it back every frame. Setting the position straight to the mouse position centers the node on the pointer; with a 20 px circle nobody noticed, with a wide pill it jumps visibly.
- Relationship lines (issue #3): the Aggregate view builds new `Relationship` objects, so any field the canvas reads (`facts` for the line style) must be copied there too, or merged lines silently lose it.
- `drawPatternLine` draws every dash as its own `AddLine`, so very large graphs cost more; part of the Release-build lag check.
- Tree layout order (issues #6, #7): ordering and placement follow only each unit's primary parent (`primaryParent`, `primaryChildren` in `tree_layout.cpp`), a `familyKey` keeps each partner's children together, and the sweeps end downwards. If siblings scatter again, check those three first. A useful measure on a fake project: people standing inside another family's sibling span, and total elbow length. Keep a test for each rule (`test_tree_layout.cpp`).
- Bus lanes: the anchor rule is written twice in `renderCanvas` (the lane pre-pass and the drawing loop). Change both or the bars get a lane of another family. Lanes are computed in world units so they do not change while zooming. Keep `restLength * scale.rest` in brackets in the spring force, or the shorter rest length has no effect.
- Graph springs (issue #19): constants in `spring_style.cpp`. Jitter that never settles means the couple spring is too stiff for the damping; a tight ball means the rest scale is too small.
- Animation (issue #20): `treeWasShown_ = treeNow;` must come AFTER the layout if/else in `renderCanvas`; without it every frame looks like the switch frame, the slide restarts forever and `layoutAnimating_` stays true. In `applyTreeLayout` the `if (startSlide || retargetSlide)` block must close before `update`, the write loop and `clear`, or they run only on the frame a slide starts. The elbow code needs three things to agree: the pre-pass maps (`parentsOf`, `couplePairs`) run while `elbowAmount > 0`, the lane pre-pass runs only in Tree mode and not while sliding, and `busFraction_.clear()` belongs at the top of that pre-pass, not in the drawing loop (there it wipes every lane before use). The drawing code must use the blended `m1`/`m2` points, or `elbowAmount` has no visible effect.
- Tree widths (issue #32): if the tree overlaps at a zoom, first work out the real zoom from the picture: rows are `kTreeSpacingY` = 120 world units apart, so row spacing in pixels / 120 = the zoom. The layout only promises clear pills down to `kTreeLayoutZoom` (0.7); labels start at the LOD threshold (0.4). A new field in `TreeLayoutInput` must also go into the `unchanged` comparison in `applyTreeLayout`, or a change to it never relays out.
- Layers (issue #33): anything keyed by the root's id must exist in every view. In Aggregate the merged node has the id of ONE member, so if a new feature stores or compares a person id (root, selection, Go to Person), check that the id is still in the people the canvas receives. When a layout looks different between layers, first compare rows and order, then look for a constant shift (a missing root); a quick way is to rebuild the three layer inputs from a fake project and run `layoutTree` on each, comparing rows, order and x (this is how #33 was found on `v10_large`).
- Camera (issue #37): `Camera::offset_` is the world point at the CENTER of the view, not a pan amount, so a change to the zoom must add the shift (`offset_ += worldBefore - worldAfter`), never assign it. A symptom of replacing it is a view that jumps to world (0, 0) (the root in Tree mode) on every wheel notch. Test a camera change with the property "the world point under the cursor stays under the cursor", which holds for any offset and zoom. When two viewport sizes appear in one formula (`.x` and `.y`), check each uses its own axis.
- Camera glide (issue #38): the id the Window gets must be the id that is DRAWN. In Aggregate that is the merged node's id, not the id of the person the user searched for, so go through `aggregateRepresentativeOf_` (rebuild the aggregate view first if `aggregateViewDirty_`). A glide that fights the user (the camera snapping back after a right-drag or a wheel notch) means the cancel line is missing in the hovered block of `renderCanvas`. `CameraMove::setTarget` keeps the start, so a target that moves a lot (Graph mode early on) makes the camera speed change, which is accepted.
- Long links (issue #34): the lane pre-pass and the drawing loop must use the same height formula (`anchor.y + (rowBelowTop - anchor.y) * fraction`, where `rowBelowTop` uses the child pill's half height), or a long link's bar and its family's bar in the same gap drift apart. Lanes are keyed by the row gap a bar sits in (`gapTop`, `gapBottom`, owner x) and not by the link's own parent and child rows; the keys compare floats, which is exact only because rows are whole multiples of `kTreeSpacingY` (`rowOf` rounds). A zero-length bar still takes a lane, so only add a bar when it has some length. The bend array is `points[6]`: two ends plus at most four bends.
- The canvas has no unit tests, so read the typed lines one by one. Mistakes that compiled in #34: the right edge of a person's slot built from `pos->second.y` instead of `.x` (every street looked blocked, so long links dropped straight through the pills); `merged.back().right - std::max(...)` with a minus where the assignment belongs (blocks never merged); `merged(k)` for `merged[k]` (a compile error that showed only when the app target was built, because the test target did not compile that file); a half-finished rename (`role` against `link.role`).
- A test count that does not change after adding tests (303 -> 303 instead of 310) means the new test file is not in `whp_tests`. A pure helper needs its `.cpp` AND its test file listed in `tests/CMakeLists.txt`; the build of the test target alone does not compile the app's own CMake list, so a typo in the helper stays hidden until the app is built too. Build both targets, and compare the count with the one you expect.
- To check a canvas change against real data without opening the app, rebuild the layer inputs from a fake project, run `layoutTree` on them, port the loop being changed to a short script, and count: links crossing pills, families that lost their shared bar, lane heights that changed. This is how #34 was measured before any code was written, and how a gap where the two margins meet exactly was found to count as a street or not depending on float noise (which is why `kTouch` exists).
- Aggregate view (decision 44): a filter that removes duplicates must key on everything that makes two items the same, not just the people involved. Two people can have more than one relationship (Couple and ParentChild together, or two couple facts in different sources), so a key of just the pair silently dropped real links, and which one survived depended on visiting order, so it looked random. The symptom was a person whose relationships differ between All Sources and Aggregate with no duplicate people involved. A quick check on a copy of the project database: take every link, map each person to their aggregate id (`person_links`), skip links inside one group, and count the distinct keys under the old and the new key; the difference is the number of links the filter wrongly drops. Couples have no direction (sort the two ids), parent links do (keep the order).

## Building a release

A release is the `windows-release` preset (Release, `/O2`, `NDEBUG`). Never ship anything from the Debug folder: it is slower and needs the Debug runtime.

Steps:
1. Configure and build. In Visual Studio pick `windows-release`, then Project -> Configure Cache and Build All. From a terminal use the **x64 Native Tools Command Prompt**: `cmake --preset windows-release`, then `cmake --build out/build/windows-release`.
2. Test the Release build: `ctest --test-dir out/build/windows-release` (one ctest entry runs every doctest case). Release can fail where Debug passes (uninitialized variables, undefined behavior).
3. Check the install layout: `cmake --install out/build/windows-release --prefix out/install`. It must hold `app.exe`, `SDL3.dll`, `sqlite3.dll` and the Visual C++ runtime DLLs (`vcruntime140*.dll`, `msvcp140*.dll`).
4. Package: run `cpack` inside `out/build/windows-release`. It writes `WHP-Program-<version>-win64.zip`.
5. Test the zip on a clean machine (Windows Sandbox is enough): it starts, opens a copy of a test project, File -> Back Up Project works, window state is remembered, and the log is at `%APPDATA%\WHP\WHP Program\whp_program.log`.
6. Version and tag: the version is `project(whp_program VERSION x.y.z)` in the root `CMakeLists.txt` (keep `vcpkg.json` in step). Commit, `git tag -a vX.Y.Z -m "..."`, then build the zip from the tagged commit.

Pitfalls found while making the first release:
- `add_compile_options` only affects targets created AFTER it. In the root `CMakeLists.txt` it must come before every `add_subdirectory`, or `/we4715 /we4716` silently does nothing. Also GCC and Clang flags are case-sensitive (`-Werror=return-type`).
- A configure from the wrong shell (not x64, or not `--preset`) builds a cache with a 32-bit `cl.exe` and no vcpkg toolchain, and the first `find_package` fails ("Could not find doctest"). Check `CMakeCache.txt` for `CMAKE_TOOLCHAIN_FILE`; if it is missing, delete the build folder and configure again.
- The `WIN32` (GUI subsystem) executable needs a `WinMain`. Include `<SDL3/SDL_main.h>` in `main.cpp` only, and write `int main(int argc, char* argv[])`. SDL renames `main` to `SDL_main`, so `int main()` becomes a different C++ function and fails with LNK2019 "unresolved external symbol SDL_main". With no console, `stdout` goes nowhere: the log file and the in-app log are the only diagnostics.
- A function that takes `std::filesystem::path` also accepts a string literal, silently. `Logger::init("whp_program.log")` kept compiling after the signature changed and kept writing to the current folder. After introducing a shared folder variable, search for leftover literals.
- Never call `.string()` on a path that can hold a user name (it goes through the ANSI code page). Pass `std::filesystem::path` through, and use `u8string()` plus `reinterpret_cast<const char*>` when a UTF-8 `std::string` is needed.
- Anything written at run time goes under `userDataFolder()` or the project folder, never relative to the current folder. After a change, start the app from another folder and check that no new files appear next to it.
- An editor autocomplete can change a CMake word (`set(CPACK_GENERATOR FindBZip2)` instead of `ZIP`); CPack then fails with "Could not create CPack generator". `CPackConfig.cmake` in the build folder shows what CPack was actually given.
- DLLs are installed with `install(FILES $<TARGET_RUNTIME_DLLS:app> DESTINATION .)`; the runtime with `InstallRequiredSystemLibraries`, after `CMAKE_INSTALL_SYSTEM_RUNTIME_DESTINATION` is set to `.`. `include(CPack)` stays last in the root file.
- ImGui keeps the `IniFilename` pointer instead of copying the text. The path lives in a `Window` member (`imguiIniPath_`) so it outlives the ImGui context; `Window` must not be copied.

## Migration fixtures

- `tests/fixtures/v9_family.db` (small) and `v9_rich.db` (23 people, events, places, citations, notes, links, plus hand-entered Hebrew, range and BC dates). The path comes from the compile definition `WHP_TEST_FIXTURES`.
- Tests copy a fixture to a temp file before opening it. NEVER open a fixture in the app or from a test directly: opening upgrades the file in place and writes a `.bak` beside it.
- Fixtures hold fake data only; the repository is public. Keep a project folder in your test area for trying things in the app.
- `v9_rich.db` contains legacy rows on purpose (imported dates with no sort value, and hand-made dates whose original text is " (missing)", issues #1 and #2). Use a freshly imported project to test anything that depends on sort values.
- A new fixture is only worth adding for a schema version that has shipped to real data.

## Folder rules for this project

- Only `C:\Users\ryan\Documents\whp\whp_program` and `...\whp\test` are valid. The assistant uses them read-only unless told otherwise (the `docs/` folder was written with explicit permission). All data is fake; test databases are throwaway.
