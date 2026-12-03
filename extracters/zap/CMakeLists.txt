cmake_minimum_required(VERSION 3.21)
project(zap LANGUAGES NONE)

if(NOT IS_ABSOLUTE "${Python3_EXECUTABLE}" OR NOT EXISTS "${Python3_EXECUTABLE}")
  message(FATAL_ERROR "Select the approved installed Python with -DPython3_EXECUTABLE=<absolute path>")
endif()
find_package(Python3 REQUIRED COMPONENTS Interpreter)

set(zap_source "${CMAKE_CURRENT_SOURCE_DIR}/../zap.py")
set(zap_staged "${CMAKE_CURRENT_BINARY_DIR}/bin/zap.py")
add_custom_command(OUTPUT "${zap_staged}"
  COMMAND "${Python3_EXECUTABLE}" -I -B -S -W error -c
    "from pathlib import Path; import sys; p = Path(sys.argv[1]); compile(p.read_bytes(), str(p), 'exec')" "${zap_source}"
  COMMAND "${CMAKE_COMMAND}" -E make_directory "${CMAKE_CURRENT_BINARY_DIR}/bin"
  COMMAND "${CMAKE_COMMAND}" -E copy "${zap_source}" "${zap_staged}"
  DEPENDS "${zap_source}"
  COMMENT "Checking and staging zap.py" VERBATIM)
add_custom_target(zap ALL DEPENDS "${zap_staged}")

include(CTest)
if(BUILD_TESTING)
  set(ZAP_PDP11 "" CACHE FILEPATH "Open SIMH PDP-11 executable for the DISKINFO check")
  add_test(NAME zap.windows COMMAND "${Python3_EXECUTABLE}" -I -B -S
    "${CMAKE_CURRENT_SOURCE_DIR}/check_zap.py" --script "${zap_staged}"
    --receipts "${CMAKE_CURRENT_BINARY_DIR}/checks/build" --pdp11 "${ZAP_PDP11}")
  set_tests_properties(zap.windows PROPERTIES RUN_SERIAL TRUE TIMEOUT 300)
endif()

install(PROGRAMS "${zap_staged}" DESTINATION bin)
install(FILES README.md windows-python-validation.md DESTINATION share/doc/zap)
