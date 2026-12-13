# 06 - Future roadmap: rendering, 3D, text and UI

Status: planning notes (written 2026-12-01). Nothing here is built yet. These are ideas and proposed
order of work, not decisions. When an item is decided, move it into `02-design-decisions.md`.

## Goals

1. View very large trees (10,000+ nodes) at once, without the renderer being the limit.
2. Graph nodes in 3D space (nodes, edges, orbit camera; no models or textures).
3. Enter and display right-to-left (RTL) text, including historical scripts and custom glyph sets.
4. Long term: an in-house UI toolkit on SDL3 (Qt is explicitly ruled out).

## Where we are today

- Canvas is drawn with ImGui's `ImDrawList` on SDL3 (SDL renderer backend).
- Visibility is capped (`kMaxVisibleNodes`, default 200) with BFS depth limiting.
- Graph mode runs force-directed physics (O(n^2) repulsion); Tree mode locks positions.
- Earlier data entry went past 2,500 nodes, so the cap is already a real limitation.
- ImGui has no bidi or text shaping; its text input assumes left-to-right.
- The app is single-threaded: database loads, tree layout, physics and drawing all run on the UI thread,
  so a slow load freezes the window (added 2026-12-06).

## Findings so far

- The visibility cap and physics cost limit the view before drawing does. `ImDrawList` can
  probably draw a few thousand simple shapes in Release; 10k+ needs culling and level of detail (LOD).
- `SDL_Renderer` and `ImDrawList` are 2D only. Real 3D needs `SDL_GPU` (depth buffer, shaders, instancing).
- `SDL_Renderer` and `SDL_GPU` cannot be mixed on one window, so GPU canvas means switching
  ImGui to its `SDL_GPU` backend (check the exact vcpkg feature name).
- RTL input and custom glyph sets need our own text stack; ImGui alone will not do.

## Proposed architecture

- **`CanvasRenderer` interface.** Takes already-culled node and edge data. Implementations:
  ImGui (today), `SDL_GPU` 2D, `SDL_GPU` 3D. Editors and data model never touch drawing.
- **`TextEngine` module** (no ImGui or SDL dependency, unit tested like `tree_layout`):
  FreeType (rasterize), HarfBuzz (shaping, OpenType features), FriBidi or SheenBidi (bidi),
  own glyph atlas. API: shape(text, font, direction) -> glyph runs; caret positions;
  hit-test (x -> index); selection rectangles.
- **Text storage rule:** names are always stored as logical-order UTF-8. Never store visual order.
  This keeps display and editing improvable later without a schema change.

## Cheap preparation (can be done in 2D, no behavior change)

1. Define the `CanvasRenderer` interface and move the current canvas drawing behind it.
2. Store positions as `vec3` (z = 0) in node positions, physics and tree layout (adopt glm).
3. `Camera` produces view and projection matrices; keep orthographic as the 2D case.
4. One `pickNode(screenPos)` function (2D distance now, ray cast later).
5. Spatial index behind an interface (grid or quadtree now, octree-ready); also used by physics.
6. Physics in 3D with z locked to 0.
7. Labels stay "project to screen, draw text" so they work in 2D and 3D.

## Phases (proposed order)

### Phase A - Scale the current canvas
- Generate a 10k-node fake dataset (the fake-source generator exists) and profile in Release, Tree mode first.
- Add view culling, LOD (dots when zoomed out, labels only when readable), spatial grid for picking.
- Lift or rework `kMaxVisibleNodes` / depth limits; check data loading cost for all nodes.
- Graph mode physics: replace O(n^2) repulsion (grid or Barnes-Hut) or freeze after settling.
- Check the ImGui draw-list vertex limit at this scale.

### Phase B - Text engine
- Build `TextEngine` and unit tests (shaping, bidi order, caret and selection geometry).
- Check Unicode coverage first: many historical scripts are already encoded (Phoenician, Imperial
  Aramaic, Nabataean, Avestan, Runic, Linear B, cuneiform, hieroglyphs); free Noto fonts exist.
- Custom fonts (PUA code points) only for scripts with no Unicode encoding. Override bidi direction
  for RTL PUA ranges. Bundle fonts with the project (`fonts/` next to `.db`/`.whproj`, and in the
  future single-file project package).
- Plan name search and sorting for custom scripts (custom comparison).
- Custom text input widget (inside ImGui first): logical/visual caret mapping, selection, clipboard, IME.
- Needed before real data entry in RTL scripts.

### Phase C - GPU canvas
- Step 1: batched `SDL_RenderGeometry` canvas (no shaders, no backend switch).
- Step 2: move window and ImGui to the `SDL_GPU` backend; add the shader build to CMake
  (SDL_shadercross or offline compile).
- Step 3: instanced `SDL_GPU` node/edge rendering. Optional later: GPU compute for physics.

### Phase D - 3D graph
- Perspective camera, orbit/pan/zoom, depth buffer, 3D physics (octree for Barnes-Hut and picking).
- Ray-cast picking; labels projected to screen.
- Tree mode stays 2D; 3D applies to Graph mode (e.g. generation as the z-axis is an idea to test).
- Prototype first with CPU projection in `ImDrawList` to judge whether 3D helps.

### Phase E - In-house UI toolkit (long term)
Immediate-mode toolkit on SDL3, migrated gradually while ImGui keeps running alongside:
1. `TextEngine` (Phase B) and a 2D batched `SDL_GPU` renderer (shared with the canvas).
2. Input and focus layer (mouse, keyboard, text input, IME, clipboard, Tab order).
3. Widgets: label, button, checkbox, text input, combo, scrolling list, tabs, tooltip,
   menu bar, nested modal stack.
4. Layout (cursor model like ImGui's, so editor code stays short).
5. Migrate leaf windows first (Date editor, pickers) to prove the toolkit, then the larger editors.
   Move whole modals at a time; never half of one.

### Phase F - Multi-threading (noted 2026-12-06, not started)
Goal: keep the window responsive during heavy work, and use more than one core where the work allows it.
Do the algorithmic fixes in Phase A first; threads multiply a good algorithm but do not rescue a bad one.

Candidates, roughly by payoff:
1. **Neighborhood loading** (`loadNeighborhood` plus the eviction pass): run as a background job, hand the
   result to the UI thread as a finished snapshot that is swapped in at the start of a frame. Biggest win:
   the window never freezes on a deep depth or a large project. Needs its own SQLite connection (one
   connection per thread) and a way to cancel a job when the depth or root changes mid-load.
2. **Tree layout** (`layoutTree` is pure): run on a worker, keep drawing the previous layout until the new
   one is ready. No stall after an edit.
3. **Graph physics**: the O(n^2) repulsion splits well across cores (read positions, write forces), but
   replacing it with a grid or Barnes-Hut (Phase A) gains more than cores do. Thread it afterwards.
4. **Drawing stays on the main thread**: `ImDrawList` and SDL are not thread-safe. Only the preparation
   (culling, LOD, label decisions) can be threaded.
5. **Eviction BFS** is O(nodes x relationships) because it rescans every relationship per person. Fix it with
   an adjacency index (algorithmic), not threads.
6. **Animation** (Phase G, issue #20) stays on the main thread. When the tree layout runs on a worker (item 2),
   start the slide when the finished layout arrives, from the positions on screen; `TweenGroup` retargets a
   slide that is already running, so a result that arrives mid-animation does not jump. Drop a stale result
   (the input changed again before it finished).

Rules to keep: only the main thread touches UI and `Window` state; workers produce immutable results that
travel through a queue consumed in the main loop (the same pattern as the existing `consume...` requests);
no shared mutable data without a lock; nothing on a worker may call ImGui or SDL drawing.

### Phase G - In-house animation library (noted 2026-12-10, first step done 2026-12-12)
Built for issue #20 (animate switching between Graph and Tree, closed), and meant to be reusable later (camera moves, panel transitions, effects on the GPU canvas):
1. Done: `libs/animation`, a pure, unit-tested core with no ImGui or SDL (decision 37): time is passed in, easing functions, `Tween` and `TweenGroup` for floats and 2D vectors, cancel, and retarget in the middle of an animation (switching layout twice quickly does not jump). Not done: a sequence/timeline.
2. Done: driven once per frame from `renderCanvas` with the frame delta; no threads. The duration is a Settings slider (Layout Switch, default 0.4 s, 0-1 s, 0 = instant).
3. Done: node positions Graph -> Tree (slide) and Tree -> Graph (blend into the physics), and the parent-child lines morph between elbows and straight lines. Done: the camera glide for Go To Person (`whp::CameraMove`, decision 41). Next: panel transitions; the camera could also glide on a refit.
4. Done: the arrowhead sits on the end of the line and follows it through the elbow morph, so Tree mode shows heads (decision 37); its motion during the morph still looks odd and can be tuned. Ideas: compute the bus lanes from the tree's target positions so the first Graph -> Tree has no height snap (issue #39); move the library into the UI toolkit (Phase E).

## Risks and costs

- Text input widget is the hardest single piece (weeks); IME for non-Latin input is difficult.
- `SDL_GPU` is newer and has fewer examples; shaders add a new language and tooling to CMake.
- Two UI systems in one frame during migration make input routing awkward.
- Losing ImGui means building accessibility and OS integration ourselves.
- RTL custom scripts need bidi overrides and a font-creation workflow (FontForge or similar).
- Threads add data races and cancellation bugs that tests find only sometimes; a background load must also release
  its database handle before the project is closed or a file is replaced (Windows keeps open files locked).

## Open questions

- What besides layout changes should animate (camera, panels, selection highlights)? The code is already its own library (`libs/animation`); the open part is which of these are worth the work first.
- Which RTL scripts first (Hebrew, Arabic, other)? Arabic-style joining needs full HarfBuzz shaping.
- Which historical scripts are unencoded and need custom fonts?
- How large is the real dataset target (10k, 50k, more)?
- Is RmlUi (HarfBuzz/FreeType based) worth evaluating before building a toolkit? Check its RTL support first.
- What labels are shown at which zoom levels (LOD rules)?
- Profile first: how much of a large load is database time, layout, eviction or drawing? That decides what is worth threading.
- Long parent-child links in dense trees (issue #34, decision 43): 5 of the 10 long links on the fake project still run close beside pills, because the rows they cross hold up to 51 people. If that bothers us with real data: draw non-primary long links dimmer, or as stubs with the full line shown while a person is selected. The Map view or a minimap (issue #36) may change what matters here.
