add_executable(${PROJECT_NAME} "${PROJECT_NAME}.c")
set_target_properties(${PROJECT_NAME} PROPERTIES C_STANDARD 99 C_STANDARD_REQUIRED YES
  C_EXTENSIONS YES RUNTIME_OUTPUT_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/bin")
if(CMAKE_C_COMPILER_ID STREQUAL "GNU")
  target_compile_options(${PROJECT_NAME} PRIVATE -Wall -Wextra -Wpedantic -Wformat=2)
endif()
if(CMAKE_GENERATOR MATCHES "Ninja")
  set_property(GLOBAL PROPERTY JOB_POOLS converter_serial=1)
  set_target_properties(${PROJECT_NAME} PROPERTIES JOB_POOL_COMPILE converter_serial JOB_POOL_LINK converter_serial)
endif()
add_custom_command(TARGET ${PROJECT_NAME} POST_BUILD
  COMMAND "${CMAKE_COMMAND}" -E copy_if_different "$<TARGET_FILE:${PROJECT_NAME}>"
    "${CMAKE_CURRENT_SOURCE_DIR}/$<TARGET_FILE_NAME:${PROJECT_NAME}>"
  BYPRODUCTS "${CMAKE_CURRENT_SOURCE_DIR}/${PROJECT_NAME}${CMAKE_EXECUTABLE_SUFFIX}" VERBATIM)
install(TARGETS ${PROJECT_NAME} RUNTIME DESTINATION bin)
install(FILES README.windows.md "${PROJECT_NAME}.c" DESTINATION "share/doc/${PROJECT_NAME}")

include(CTest)
if(BUILD_TESTING AND WIN32)
  find_package(Python3 REQUIRED COMPONENTS Interpreter)
  add_test(NAME ${PROJECT_NAME}.windows COMMAND "${Python3_EXECUTABLE}" -I -B -S
    "${CMAKE_CURRENT_LIST_DIR}/check_converter.py" --exe "$<TARGET_FILE:${PROJECT_NAME}>"
    --tests "${CMAKE_CURRENT_SOURCE_DIR}/checks.py" --receipts "${CMAKE_CURRENT_BINARY_DIR}/checks/build")
  set_tests_properties(${PROJECT_NAME}.windows PROPERTIES RUN_SERIAL TRUE TIMEOUT 300)
endif()
