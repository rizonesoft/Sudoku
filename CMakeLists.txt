cmake_minimum_required(VERSION 4.0)
project(Sudoku LANGUAGES C)
include("${IMPOSSIBLE_SDK_DIR}/cmake/ImpossibleSDK.cmake")
include_directories(engine src)
set(ENGINE engine/engine.c engine/solve.c engine/techniques.c engine/make.c engine/game.c engine/daily.c engine/own.c engine/hint.c engine/store.c)
set(STYLE src/typeface.c src/colours.c src/surface.c)

# The icon and the version that Windows shows, from app.json.
set(ABOUT "${CMAKE_BINARY_DIR}/about")
set(ABOUT_FROM app.json CHANGELOG.md identity/icon.ico tools/make_resource.py)
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS ${ABOUT_FROM})
execute_process(COMMAND "${Python3_EXECUTABLE}" "${CMAKE_SOURCE_DIR}/tools/make_resource.py" "${ABOUT}" COMMAND_ERROR_IS_FATAL ANY)
set_source_files_properties("${ABOUT}/Sudoku.rc" PROPERTIES OBJECT_DEPENDS "${ABOUT}/Sudoku.ico")

impossible_add_program(Sudoku WINDOW TIER 2 SOURCES "${ABOUT}/Sudoku.rc" src/main.c src/accessible.c src/telling.c src/place.c src/flow.c src/opening.c src/reading.c src/own_view.c src/maker.c src/window.c src/parts.c src/keys.c src/scroll.c src/play.c src/message.c src/menus.c src/calendar.c src/question.c src/settings.c src/grid.c src/store_file.c ${ENGINE} ${STYLE})
# What the linker took, which decides whose notices go into the archive (tools/package.py).
target_link_options(Sudoku PRIVATE "-Wl,-Map,${CMAKE_BINARY_DIR}/Sudoku.map")
# What the build linked last, so that the tools that measure it refuse any other program of that name.
add_custom_command(TARGET Sudoku POST_BUILD COMMAND "${CMAKE_COMMAND}" -E sha256sum Sudoku.exe > Sudoku.sha256 WORKING_DIRECTORY "${CMAKE_BINARY_DIR}" VERBATIM)
impossible_add_program(engine-tests CONSOLE TIER 0 SOURCES tests/engine_tests.c ${ENGINE})
impossible_add_program(appearance-tests CONSOLE TIER 0 SOURCES tests/appearance_tests.c ${STYLE})
impossible_add_program(window-tests CONSOLE TIER 0 SOURCES tests/window_tests.c tests/grid_tests.c tests/key_tests.c tests/play_tests.c tests/key_list.c tests/message_tests.c tests/menu_tests.c tests/size_tests.c src/window.c src/parts.c src/keys.c src/scroll.c src/play.c src/message.c src/menus.c src/calendar.c src/question.c src/settings.c src/grid.c ${ENGINE} ${STYLE})
impossible_add_program(scroll-tests CONSOLE TIER 0 SOURCES tests/scroll_tests.c src/window.c src/parts.c src/keys.c src/scroll.c src/play.c src/message.c src/menus.c src/calendar.c src/question.c src/settings.c src/grid.c ${ENGINE} ${STYLE})
impossible_add_program(flow-tests CONSOLE TIER 1 SOURCES tests/flow_tests.c src/flow.c src/opening.c src/reading.c src/own_view.c src/maker.c src/window.c src/parts.c src/keys.c src/scroll.c src/play.c src/message.c src/menus.c src/calendar.c src/question.c src/settings.c src/grid.c ${ENGINE} ${STYLE})
impossible_add_program(own-view-tests CONSOLE TIER 2 SOURCES tests/own_view_tests.c src/flow.c src/opening.c src/reading.c src/own_view.c src/maker.c src/window.c src/parts.c src/keys.c src/scroll.c src/play.c src/message.c src/menus.c src/calendar.c src/question.c src/settings.c src/grid.c ${ENGINE} ${STYLE})
impossible_add_program(reading-tests CONSOLE TIER 2 SOURCES tests/reading_tests.c src/flow.c src/opening.c src/reading.c src/own_view.c src/maker.c src/window.c src/parts.c src/keys.c src/scroll.c src/play.c src/message.c src/menus.c src/calendar.c src/question.c src/settings.c src/grid.c ${ENGINE} ${STYLE})
impossible_add_program(settings-tests CONSOLE TIER 2 SOURCES tests/settings_tests.c src/flow.c src/opening.c src/reading.c src/own_view.c src/maker.c src/window.c src/parts.c src/keys.c src/scroll.c src/play.c src/message.c src/menus.c src/calendar.c src/question.c src/settings.c src/grid.c ${ENGINE} ${STYLE})
impossible_add_program(part-tests CONSOLE TIER 2 SOURCES tests/part_tests.c tests/themes.c src/flow.c src/opening.c src/reading.c src/own_view.c src/maker.c src/window.c src/parts.c src/keys.c src/scroll.c src/play.c src/message.c src/menus.c src/calendar.c src/question.c src/settings.c src/grid.c ${ENGINE} ${STYLE})
impossible_add_program(keeping-tests CONSOLE TIER 2 SOURCES tests/keeping_tests.c src/flow.c src/opening.c src/reading.c src/own_view.c src/maker.c src/window.c src/parts.c src/keys.c src/scroll.c src/play.c src/message.c src/menus.c src/calendar.c src/question.c src/settings.c src/grid.c ${ENGINE} ${STYLE})
impossible_add_program(place-tests CONSOLE TIER 0 SOURCES tests/place_tests.c src/place.c)
impossible_add_program(Sudoku-capture WINDOW NOT_SHIPPED TIER 2 SOURCES tests/capture.c tests/states.c tests/themes.c src/accessible.c src/telling.c src/flow.c src/opening.c src/reading.c src/store_file.c src/maker.c src/own_view.c src/window.c src/parts.c src/keys.c src/scroll.c src/play.c src/message.c src/menus.c src/calendar.c src/question.c src/settings.c src/grid.c ${ENGINE} ${STYLE})
impossible_add_program(scale-tests CONSOLE TIER 2 SOURCES tests/scale_tests.c tests/states.c tests/themes.c tests/ink.c src/flow.c src/opening.c src/reading.c src/store_file.c src/maker.c src/own_view.c src/window.c src/parts.c src/keys.c src/scroll.c src/play.c src/message.c src/menus.c src/calendar.c src/question.c src/settings.c src/grid.c ${ENGINE} ${STYLE})
impossible_add_program(contrast-tests CONSOLE TIER 2 SOURCES tests/contrast_tests.c tests/states.c tests/themes.c tests/ink.c src/flow.c src/opening.c src/reading.c src/store_file.c src/maker.c src/own_view.c src/window.c src/parts.c src/keys.c src/scroll.c src/play.c src/message.c src/menus.c src/calendar.c src/question.c src/settings.c src/grid.c ${ENGINE} ${STYLE})
impossible_add_program(accessible-tests CONSOLE TIER 2 SOURCES tests/accessible_tests.c tests/accessible_store.c src/accessible.c src/telling.c src/place.c src/flow.c src/opening.c src/reading.c src/own_view.c src/maker.c src/window.c src/parts.c src/keys.c src/scroll.c src/play.c src/message.c src/menus.c src/calendar.c src/question.c src/settings.c src/grid.c ${ENGINE} ${STYLE})
impossible_add_program(live-window WINDOW NOT_SHIPPED TIER 2 SOURCES tests/live_window.c src/accessible.c src/telling.c src/place.c src/flow.c src/opening.c src/reading.c src/own_view.c src/maker.c src/window.c src/parts.c src/keys.c src/scroll.c src/play.c src/message.c src/menus.c src/calendar.c src/question.c src/settings.c src/grid.c src/store_file.c ${ENGINE} ${STYLE})
impossible_add_program(clipboard-read CONSOLE TIER 2 SOURCES tests/clipboard_read.c src/own_view.c src/window.c src/parts.c src/keys.c src/scroll.c src/play.c src/message.c src/menus.c src/calendar.c src/question.c src/settings.c src/grid.c ${ENGINE} ${STYLE})
# A signed number that overflows stops this program, so that its tests find one the compiler hides.
target_compile_options(scroll-tests PRIVATE -fsanitize=signed-integer-overflow -fsanitize-trap=signed-integer-overflow)
# The program with a fault that tests/test_measure.py plants by the name of its file.
impossible_add_program(planted WINDOW NOT_SHIPPED TIER 2 SOURCES tests/planted.c src/accessible.c src/telling.c src/place.c src/flow.c src/opening.c src/reading.c src/own_view.c src/maker.c src/window.c src/parts.c src/keys.c src/scroll.c src/play.c src/message.c src/menus.c src/calendar.c src/question.c src/settings.c src/grid.c src/store_file.c ${ENGINE} ${STYLE})
# No grid is known that takes the engine to its limits, so the test of one's own puzzle can give those answers itself.
set_source_files_properties(src/own_view.c PROPERTIES COMPILE_DEFINITIONS
    "$<$<STREQUAL:$<TARGET_PROPERTY:NAME>,own-view-tests>:own_check=check_probe>")
# The live window test measures how long the disk takes to write the save.
set_source_files_properties(src/store_file.c PROPERTIES COMPILE_DEFINITIONS
    "$<$<STREQUAL:$<TARGET_PROPERTY:NAME>,live-window>:im_file_lock_write=timed_lock_write>")
