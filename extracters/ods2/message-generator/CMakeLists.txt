cmake_minimum_required(VERSION 3.23)
project(ods2_message LANGUAGES C)
find_package(Perl REQUIRED)
set(ods2 "${CMAKE_CURRENT_SOURCE_DIR}/..")
set(stage "${CMAKE_CURRENT_BINARY_DIR}/bin")
set(catalog "${CMAKE_CURRENT_BINARY_DIR}/catalog")
set(ODS2_MESSAGE_INPUTS "${ods2}/vms_messages_en_us.msg;${ods2}/en_us.msg"
    CACHE STRING "Ordered list of absolute .h or .msg paths for the catalog")

add_custom_command(OUTPUT "${stage}/message"
    COMMAND "${CMAKE_COMMAND}" -E env LC_ALL=C "${PERL_EXECUTABLE}" -w -c "${ods2}/message"
    COMMAND "${CMAKE_COMMAND}" -E make_directory "${stage}"
    COMMAND "${CMAKE_COMMAND}" -E copy_if_different "${ods2}/message" "${stage}/message"
    DEPENDS "${ods2}/message" VERBATIM)
add_custom_command(OUTPUT "${catalog}/messages.mt"
    COMMAND "${CMAKE_COMMAND}" -E make_directory "${catalog}"
    COMMAND "${CMAKE_COMMAND}" -E env LC_ALL=C "${PERL_EXECUTABLE}" "${stage}/message"
        -qt ${ODS2_MESSAGE_INPUTS} "${catalog}/messages.mt"
    DEPENDS "${stage}/message" ${ODS2_MESSAGE_INPUTS} VERBATIM)
add_executable(catalog_writer "${ods2}/genmsg.c" "${catalog}/messages.mt")
set_source_files_properties("${catalog}/messages.mt" PROPERTIES HEADER_FILE_ONLY TRUE)
target_include_directories(catalog_writer PRIVATE "${catalog}")
target_compile_definitions(catalog_writer PRIVATE TABLEFILE="messages.mt")
target_compile_features(catalog_writer PRIVATE c_std_11)
target_compile_options(catalog_writer PRIVATE -Wall -Wextra)
add_custom_command(OUTPUT "${catalog}/messages.mdf"
    COMMAND catalog_writer -q "${catalog}/messages.mdf"
    DEPENDS catalog_writer VERBATIM)
add_custom_target(message_catalog ALL DEPENDS "${catalog}/messages.mdf")

include(CTest)
if(BUILD_TESTING)
    find_package(Python3 REQUIRED COMPONENTS Interpreter)
    add_test(NAME ods2-message.windows COMMAND "${Python3_EXECUTABLE}" -I -B -S
        "${ods2}/../../converters/support/check_converter.py"
        --exe "${stage}/message" --interpreter "${PERL_EXECUTABLE}"
        --tests "${CMAKE_CURRENT_SOURCE_DIR}/checks.py" --receipts "${CMAKE_CURRENT_BINARY_DIR}/checks/build")
    set_tests_properties(ods2-message.windows PROPERTIES RUN_SERIAL TRUE TIMEOUT 300)
endif()
install(PROGRAMS "${stage}/message" DESTINATION bin)
install(FILES "${ods2}/en_us.msg" "${ods2}/vms_messages_en_us.msg"
    "${ods2}/vms_msgdefs.h" "${ods2}/vms_msgdump.en_us.msg" DESTINATION share/ods2/message)
install(FILES README.windows.md DESTINATION share/doc/ods2-message)
