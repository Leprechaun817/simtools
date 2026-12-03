cmake_minimum_required(VERSION 3.21)
project(RawCopy LANGUAGES C)

add_executable(RawCopy RawCopy.c)
set_target_properties(RawCopy PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/bin")
add_custom_command(TARGET RawCopy POST_BUILD
    COMMAND "${CMAKE_COMMAND}" -E copy_if_different
        "$<TARGET_FILE:RawCopy>" "${CMAKE_CURRENT_SOURCE_DIR}/$<TARGET_FILE_NAME:RawCopy>"
    BYPRODUCTS "${CMAKE_CURRENT_SOURCE_DIR}/RawCopy${CMAKE_EXECUTABLE_SUFFIX}"
    COMMENT "Placing RawCopy executable in its utility directory" VERBATIM)

include(CTest)
if(BUILD_TESTING AND WIN32)
    find_program(RAWCOPY_PWSH NAMES pwsh PATHS "C:/Program Files/PowerShell/7" REQUIRED NO_DEFAULT_PATH)
    add_executable(rawcopy_fault tests/rawcopy_fault.c)
    set_target_properties(rawcopy_fault PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/tests")
    foreach(case IN ITEMS help arguments boundaries overwrite missing-input missing-output-parent
            input-directory output-directory same-file hardlink alias read-only-output locked-input
            locked-output device-output raw-device large-file read-error short-read premature-eof
            zero-read short-write flush-error close-output close-input)
        add_test(NAME rawcopy.${case} COMMAND "${RAWCOPY_PWSH}" -NoProfile -File
            "${CMAKE_CURRENT_SOURCE_DIR}/tests/Check-RawCopy.ps1"
            -Executable "$<TARGET_FILE:RawCopy>" -FaultExecutable "$<TARGET_FILE:rawcopy_fault>"
            -Case "${case}" -EvidenceRoot "${CMAKE_CURRENT_BINARY_DIR}/checks")
        set_tests_properties(rawcopy.${case} PROPERTIES RUN_SERIAL TRUE TIMEOUT 180)
    endforeach()
    set_tests_properties(rawcopy.large-file PROPERTIES TIMEOUT 600)
endif()

if(CMAKE_GENERATOR MATCHES "Ninja")
    set_property(GLOBAL PROPERTY JOB_POOLS rawcopy_serial=1)
endif()
foreach(target IN ITEMS RawCopy rawcopy_fault)
    if(TARGET ${target})
        set_target_properties(${target} PROPERTIES C_STANDARD 99 C_STANDARD_REQUIRED YES C_EXTENSIONS NO)
        if(CMAKE_C_COMPILER_ID STREQUAL "GNU")
            target_compile_options(${target} PRIVATE -Wall -Wextra -Wshadow -Wpedantic
                -Wformat=2 -Wconversion -Woverflow -Wstrict-overflow)
        endif()
        if(CMAKE_GENERATOR MATCHES "Ninja")
            set_target_properties(${target} PROPERTIES JOB_POOL_COMPILE rawcopy_serial JOB_POOL_LINK rawcopy_serial)
        endif()
    endif()
endforeach()
install(TARGETS RawCopy RUNTIME DESTINATION bin)
install(FILES RawCopy.txt README.cmake.md windows-gcc-validation.md DESTINATION share/doc/rawcopy)
