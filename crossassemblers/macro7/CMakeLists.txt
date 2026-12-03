cmake_minimum_required(VERSION 3.23)
project(macro7 LANGUAGES C)
include(../../converters/support/Converter.cmake)
target_sources(macro7 PRIVATE ../asm_io.c)
