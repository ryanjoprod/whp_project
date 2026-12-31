find_package(SDL3 CONFIG REQUIRED)

add_executable(app WIN32
  main.cpp
  app.cpp
  app_paths.cpp
  camera.cpp
  camera_move.cpp
  project.cpp
  logger.cpp
  window.cpp
  window_titlebar.cpp
  window_canvas.cpp
  window_dialogs.cpp
  window_person_editor.cpp
  window_relationship_editor.cpp
  window_sources.cpp
  app_settings.cpp
  id_generator.cpp
  window_citations.cpp
  window_date_editor.cpp
  window_places.cpp
  window_events.cpp
  window_state.cpp
  relationship_style.cpp
  node_shape.cpp
  bus_lanes.cpp
  spring_style.cpp
  edge_route.cpp
  fact_form.cpp
  text_format.cpp
  child_list.cpp
  name_form.cpp
  tree_layout.cpp
  type_choices.cpp
  place_logic.cpp
  source_logic.cpp
  child_link_plan.cpp
  window_people_groups.cpp
  recent_projects.cpp
  date_edit.cpp
  person_picker_logic.cpp
  window_person_picker.cpp
  event_picker_logic.cpp
)

target_link_libraries(app PRIVATE storage animation SDL3::SDL3-shared whp_imgui)
target_compile_definitions(app PRIVATE WHP_VERSION="${PROJECT_VERSION}")

if (MSVC)
  target_link_options(app PRIVATE /ENTRY:mainCRTStartup)
endif()

install(TARGETS app RUNTIME DESTINATION .)

if (WIN32)
  # The DLLs the app needs next to it (SDL3.dll, sqlite3.dll)
  install(FILES $<TARGET_RUNTIME_DLLS:app> DESTINATION .)
endif()
