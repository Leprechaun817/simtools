cmake_minimum_required(VERSION 3.21)
project(vhd_util LANGUAGES C)
if(NOT WIN32)
    message(FATAL_ERROR "This CMake workflow qualifies the Windows port. Use the existing Makefile on Unix.")
endif()

add_library(vhd STATIC ../libvhd/libvhd.c ../libvhd/relative-path.c)
target_include_directories(vhd PUBLIC ../libvhd/include)
target_link_libraries(vhd PUBLIC rpcrt4)
add_executable(vhd-util vhd-util.c atomicio.c gnugetopt.c libvhd-journal.c
    vhd-util-check.c vhd-util-coalesce.c vhd-util-create.c vhd-util-fill.c
    vhd-util-modify.c vhd-util-query.c vhd-util-read.c vhd-util-repair.c
    vhd-util-resize.c vhd-util-revert.c vhd-util-set-field.c vhd-util-snapshot.c)
target_include_directories(vhd-util PRIVATE include)
target_link_libraries(vhd-util PRIVATE vhd)
target_compile_options(vhd-util PRIVATE -include "${CMAKE_CURRENT_SOURCE_DIR}/include/vhd-util-win32.h")
set_target_properties(vhd-util PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/bin")
add_custom_command(TARGET vhd-util POST_BUILD
    COMMAND "${CMAKE_COMMAND}" -E copy_if_different "$<TARGET_FILE:vhd-util>"
        "${CMAKE_CURRENT_SOURCE_DIR}/$<TARGET_FILE_NAME:vhd-util>"
    BYPRODUCTS "${CMAKE_CURRENT_SOURCE_DIR}/vhd-util.exe"
    COMMENT "Placing vhd-util in its utility directory" VERBATIM)
set_property(GLOBAL PROPERTY JOB_POOLS vhd_serial=1)
foreach(target IN ITEMS vhd vhd-util)
    set_target_properties(${target} PROPERTIES C_STANDARD 99 C_STANDARD_REQUIRED YES C_EXTENSIONS YES
        JOB_POOL_COMPILE vhd_serial JOB_POOL_LINK vhd_serial)
    target_compile_definitions(${target} PRIVATE _FILE_OFFSET_BITS=64)
    target_compile_options(${target} PRIVATE -Wall -Wextra -Wformat=2)
endforeach()
include(CTest)
if(BUILD_TESTING)
    add_executable(vhd-fixture tests/vhd_fixture.c)
    target_link_libraries(vhd-fixture PRIVATE vhd virtdisk)
    target_compile_definitions(vhd-fixture PRIVATE _FILE_OFFSET_BITS=64)
    target_compile_options(vhd-fixture PRIVATE -Wall -Wextra -Wformat=2)
    set_target_properties(vhd-fixture PROPERTIES C_STANDARD 99 C_STANDARD_REQUIRED YES
        RUNTIME_OUTPUT_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/tests"
        JOB_POOL_COMPILE vhd_serial JOB_POOL_LINK vhd_serial)
    find_program(VHD_PWSH NAMES pwsh PATHS "C:/Program Files/PowerShell/7" REQUIRED NO_DEFAULT_PATH)
    foreach(case IN ITEMS cli invalid-arguments create-dynamic create-fixed existing-output read-bitmap
            fill snapshot snapshot-depth coalesce modify-parent hidden resize-dynamic resize-fixed
            shrink-refusal journal-revert fixed-revert repair corruption read-bounds large-offset
            large-physical-offset library-contracts physical-size qemu-import locked-readonly)
        add_test(NAME vhd-util.${case} COMMAND "${VHD_PWSH}" -NoProfile -File
            "${CMAKE_CURRENT_SOURCE_DIR}/tests/Check-VhdUtil.ps1"
            -Executable "$<TARGET_FILE:vhd-util>" -FixtureExecutable "$<TARGET_FILE:vhd-fixture>"
            -Case "${case}" -EvidenceRoot "${CMAKE_CURRENT_BINARY_DIR}/checks")
        set_tests_properties(vhd-util.${case} PROPERTIES RUN_SERIAL TRUE TIMEOUT 300)
    endforeach()
endif()
install(TARGETS vhd-util RUNTIME DESTINATION bin)
install(FILES README INSTALL COPYING README.cmake.md windows-gcc-validation.md DESTINATION share/doc/vhd-util)
