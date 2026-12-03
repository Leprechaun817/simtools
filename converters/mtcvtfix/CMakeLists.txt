cmake_minimum_required(VERSION 3.23)
project(mtcvtfix LANGUAGES C)
include(../support/Converter.cmake)
target_sources(mtcvtfix PRIVATE ../support/tape_convert.c)
