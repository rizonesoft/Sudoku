# Standalone Windows fault fixture. The SDK marks this binary as non-shippable.
cmake_minimum_required(VERSION 4.0)
project(SudokuStorageTests LANGUAGES C)
include("${IMPOSSIBLE_SDK_DIR}/cmake/ImpossibleSDK.cmake")
set(app "${CMAKE_CURRENT_SOURCE_DIR}/../..")
file(GLOB engine "${app}/engine/*.c")
set(page "${app}/src/settings.c" "${app}/src/window.c" "${app}/src/parts.c" "${app}/src/keys.c" "${app}/src/scroll.c" "${app}/src/play.c" "${app}/src/message.c" "${app}/src/menus.c" "${app}/src/calendar.c" "${app}/src/question.c"
    "${app}/src/grid.c" "${app}/src/typeface.c" "${app}/src/colours.c" "${app}/src/surface.c")
set(flow "${app}/src/accessible.c" "${app}/src/telling.c" "${app}/src/flow.c" "${app}/src/opening.c" "${app}/src/place.c" "${app}/src/reading.c" "${app}/src/own_view.c" "${app}/src/maker.c")
add_executable(storage-fixture fixture.c "${app}/src/store_file.c" ${flow} ${page} ${engine})
add_executable(close-fixture close.c "${app}/src/store_file.c" ${flow} ${page} ${engine})
# The saving part of the storage fixture makes its puzzles through a count, and that of the other one writes to a disk
# that can be full.
set(counts "$<STREQUAL:$<TARGET_PROPERTY:NAME>,storage-fixture>")
set_source_files_properties("${app}/engine/store.c" "${app}/src/store_file.c" PROPERTIES COMPILE_DEFINITIONS
    "$<${counts}:make=counted_make>;$<${counts}:daily_make=counted_daily_make>;$<$<NOT:${counts}>:im_file_lock_write=on_this_disk>")
# It also reads what a save came to that the window asked for.
set_source_files_properties("${app}/src/flow.c" PROPERTIES COMPILE_DEFINITIONS "$<${counts}:save_again=seen_again>")
foreach(target storage-fixture close-fixture)
    target_include_directories(${target} PRIVATE "${app}/engine" "${app}/src")
    target_compile_features(${target} PRIVATE c_std_23)
    target_compile_options(${target} PRIVATE -ffreestanding -fno-stack-protector -Wall -Wextra -Werror)
    target_link_options(${target} PRIVATE -nostdlib -Wl,--entry=impossible_start -Wl,--gc-sections)
    target_link_libraries(${target} PRIVATE ImpossibleFileTest ImpossibleParts ImpossibleUI)
endforeach()
target_link_options(storage-fixture PRIVATE -Wl,--subsystem,console)
target_link_options(close-fixture PRIVATE -Wl,--subsystem,windows)
