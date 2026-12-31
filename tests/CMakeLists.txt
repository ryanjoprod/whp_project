find_package(doctest CONFIG REQUIRED)

add_executable(whp_tests
  test_main.cpp
  app/test_window_state.cpp
  app/test_relationship_style.cpp
  app/test_node_shape.cpp
  app/test_bus_lanes.cpp
  app/test_spring_style.cpp
  app/test_camera.cpp
  app/test_camera_move.cpp
  app/test_edge_route.cpp
  app/test_fact_form.cpp
  app/test_text_format.cpp
  app/test_child_list.cpp
  app/test_name_form.cpp
  app/test_tree_layout.cpp
  app/test_type_choices.cpp
  app/test_place_logic.cpp
  app/test_source_logic.cpp
  app/test_child_link_plan.cpp
  app/test_recent_projects.cpp
  app/test_date_edit.cpp
  app/test_person_picker_logic.cpp
  app/test_event_picker_logic.cpp
  ${CMAKE_SOURCE_DIR}/src/app/window_state.cpp
  ${CMAKE_SOURCE_DIR}/src/app/relationship_style.cpp
  ${CMAKE_SOURCE_DIR}/src/app/node_shape.cpp
  ${CMAKE_SOURCE_DIR}/src/app/bus_lanes.cpp
  ${CMAKE_SOURCE_DIR}/src/app/spring_style.cpp
  ${CMAKE_SOURCE_DIR}/src/app/camera.cpp
  ${CMAKE_SOURCE_DIR}/src/app/camera_move.cpp
  ${CMAKE_SOURCE_DIR}/src/app/edge_route.cpp
  ${CMAKE_SOURCE_DIR}/src/app/fact_form.cpp
  ${CMAKE_SOURCE_DIR}/src/app/text_format.cpp
  ${CMAKE_SOURCE_DIR}/src/app/child_list.cpp
  ${CMAKE_SOURCE_DIR}/src/app/name_form.cpp
  ${CMAKE_SOURCE_DIR}/src/app/tree_layout.cpp
  ${CMAKE_SOURCE_DIR}/src/app/type_choices.cpp
  ${CMAKE_SOURCE_DIR}/src/app/place_logic.cpp
  ${CMAKE_SOURCE_DIR}/src/app/source_logic.cpp
  ${CMAKE_SOURCE_DIR}/src/app/child_link_plan.cpp
  ${CMAKE_SOURCE_DIR}/src/app/recent_projects.cpp
  ${CMAKE_SOURCE_DIR}/src/app/date_edit.cpp
  ${CMAKE_SOURCE_DIR}/src/app/person_picker_logic.cpp
  ${CMAKE_SOURCE_DIR}/src/app/event_picker_logic.cpp
  animation/test_easing.cpp
  animation/test_tween.cpp
  gedcomx/test_person_parser.cpp
  gedcomx/test_fact_serializer.cpp
  gedcomx/test_person_serializer.cpp
  gedcomx/test_relationship_serializer.cpp
  gedcomx/test_source_description_serializer.cpp
  gedcomx/test_source_export.cpp
  gedcomx/test_event_serializer.cpp
  gedcomx/test_place_remap.cpp
  gedcomx/test_place_serializer.cpp
  gedcomx/test_date_parts.cpp
  gedcomx/test_hebrew_calendar.cpp
  storage/test_person_storage.cpp
  storage/test_aggregate_storage.cpp
  storage/test_relationship_storage.cpp
  storage/test_places_storage.cpp
  storage/test_citation_storage.cpp
  storage/test_event_storage.cpp
  storage/test_references_storage.cpp
  storage/test_document_storage.cpp
  storage/test_schema_version.cpp
  storage/test_migrations.cpp
  storage/test_place_import.cpp
  storage/test_backup.cpp
  storage/test_custom_types.cpp
  storage/test_sort_values.cpp
  storage/test_people_groups.cpp
)

target_compile_definitions(whp_tests PRIVATE WHP_TEST_FIXTURES="${CMAKE_SOURCE_DIR}/tests/fixtures")
target_include_directories(whp_tests PRIVATE ${CMAKE_CURRENT_SOURCE_DIR} ${CMAKE_SOURCE_DIR}/src/app)
target_link_libraries(whp_tests PRIVATE gedcomx storage animation doctest::doctest whp_imgui)

add_test(NAME whp_tests COMMAND whp_tests)
