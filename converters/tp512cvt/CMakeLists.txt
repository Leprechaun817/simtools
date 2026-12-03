cmake_minimum_required(VERSION 3.23)
project(tp512cvt LANGUAGES C)
include(../support/Converter.cmake)
target_sources(tp512cvt PRIVATE ../support/tape_convert.c)
