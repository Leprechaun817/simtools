cmake_minimum_required(VERSION 3.23)
project(macro8x LANGUAGES C)
include(../../converters/support/Converter.cmake)
target_sources(macro8x PRIVATE ../asm_io.c)
