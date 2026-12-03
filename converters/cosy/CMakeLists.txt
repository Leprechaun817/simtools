cmake_minimum_required(VERSION 3.23)
project(cosy LANGUAGES C)
include(../support/Converter.cmake)
install(FILES cosy.txt cosy_output.h DESTINATION share/doc/cosy)
