cmake_minimum_required(VERSION 3.23)
project(macro11 LANGUAGES C)
include(../../converters/support/Converter.cmake)
target_sources(macro11 PRIVATE
  ../asm_io.c assemble.c assemble_globals.c assemble_aux.c extree.c listing.c macros.c
  parse.c rept_irpc.c symbols.c mlb2.c mlb-rsx.c mlb-rt11.c object.c stream2.c util.c rad50.c)
# The simtools vendor tree carries the compiler version in macro11.h.
file(CONFIGURE OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/git-info.h" CONTENT "#undef GIT_VERSION\n")
target_include_directories(macro11 PRIVATE "${CMAKE_CURRENT_BINARY_DIR}")
target_link_libraries(macro11 PRIVATE m)

add_executable(dumpobj dumpobj.c rad50.c ../asm_io.c)
set_target_properties(dumpobj PROPERTIES C_STANDARD 99 C_STANDARD_REQUIRED YES
  RUNTIME_OUTPUT_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/bin")
if(CMAKE_C_COMPILER_ID STREQUAL "GNU")
  target_compile_options(dumpobj PRIVATE -Wall -Wextra -Wpedantic -Wformat=2)
endif()
if(CMAKE_GENERATOR MATCHES "Ninja")
  set_target_properties(dumpobj PROPERTIES JOB_POOL_COMPILE converter_serial JOB_POOL_LINK converter_serial)
endif()
add_custom_command(TARGET dumpobj POST_BUILD
  COMMAND "${CMAKE_COMMAND}" -E copy_if_different "$<TARGET_FILE:dumpobj>"
    "${CMAKE_CURRENT_SOURCE_DIR}/$<TARGET_FILE_NAME:dumpobj>"
  BYPRODUCTS "${CMAKE_CURRENT_SOURCE_DIR}/dumpobj${CMAKE_EXECUTABLE_SUFFIX}" VERBATIM)
install(TARGETS dumpobj RUNTIME DESTINATION bin)
install(FILES LICENSE README DESTINATION share/doc/macro11)
install(FILES obj2bin/obj2bin.pl obj2bin/README.md DESTINATION share/macro11/obj2bin)
