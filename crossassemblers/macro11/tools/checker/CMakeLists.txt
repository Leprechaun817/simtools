cmake_minimum_required(VERSION 3.23)
project(checker LANGUAGES NONE)
find_package(Perl REQUIRED)
set(CHECKER_DUMPOBJ "${CMAKE_CURRENT_SOURCE_DIR}/../../dumpobj.exe" CACHE FILEPATH
    "Qualified MACRO-11 dumpobj executable to deploy with checker.pl")
if(NOT EXISTS "${CHECKER_DUMPOBJ}")
  message(FATAL_ERROR "Build dumpobj from crossassemblers/macro11 or set CHECKER_DUMPOBJ")
endif()

set(script "${CMAKE_CURRENT_SOURCE_DIR}/../checker.pl")
set(stage "${CMAKE_CURRENT_BINARY_DIR}/bin")
add_custom_command(OUTPUT "${stage}/checker.pl" "${stage}/dumpobj.exe"
  COMMAND "${CMAKE_COMMAND}" -E env LC_ALL=C "${PERL_EXECUTABLE}" -w -c "${script}"
  COMMAND "${CMAKE_COMMAND}" -E make_directory "${stage}"
  COMMAND "${CMAKE_COMMAND}" -E copy_if_different "${script}" "${stage}/checker.pl"
  COMMAND "${CMAKE_COMMAND}" -E copy_if_different "${CHECKER_DUMPOBJ}" "${stage}/dumpobj.exe"
  DEPENDS "${script}" "${CHECKER_DUMPOBJ}"
  COMMENT "Checking Perl syntax and staging checker.pl with dumpobj" VERBATIM)
add_custom_target(checker ALL DEPENDS "${stage}/checker.pl" "${stage}/dumpobj.exe")

include(CTest)
if(BUILD_TESTING)
  find_package(Python3 REQUIRED COMPONENTS Interpreter)
  add_test(NAME checker.windows COMMAND "${Python3_EXECUTABLE}" -I -B -S
    "${CMAKE_CURRENT_SOURCE_DIR}/../../../../converters/support/check_converter.py"
    --exe "${stage}/checker.pl" --interpreter "${PERL_EXECUTABLE}"
    --tests "${CMAKE_CURRENT_SOURCE_DIR}/checks.py" --receipts "${CMAKE_CURRENT_BINARY_DIR}/checks/build")
  set_tests_properties(checker.windows PROPERTIES RUN_SERIAL TRUE TIMEOUT 300)
endif()
install(PROGRAMS "${stage}/checker.pl" "${stage}/dumpobj.exe" DESTINATION bin)
install(FILES README.windows.md DESTINATION share/doc/checker)
