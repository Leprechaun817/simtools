cmake_minimum_required(VERSION 3.23)
project(macro1 LANGUAGES C)
include(../../converters/support/Converter.cmake)
target_sources(macro1 PRIVATE ../asm_io.c)
