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

## Risks and costs

- Text input widget is the hardest single piece (weeks); IME for non-Latin input is difficult.
- `SDL_GPU` is newer and has fewer examples; shaders add a new language and tooling to CMake.
- Two UI systems in one frame during migration make input routing awkward.
- Losing ImGui means building accessibility and OS integration ourselves.
- RTL custom scripts need bidi overrides and a font-creation workflow (FontForge or similar).

## Open questions

- Which RTL scripts first (Hebrew, Arabic, other)? Arabic-style joining needs full HarfBuzz shaping.
- Which historical scripts are unencoded and need custom fonts?
- How large is the real dataset target (10k, 50k, more)?
- Is RmlUi (HarfBuzz/FreeType based) worth evaluating before building a toolkit? Check its RTL support first.
- What labels are shown at which zoom levels (LOD rules)?
