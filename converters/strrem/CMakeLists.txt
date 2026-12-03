cmake_minimum_required(VERSION 3.23)
project(strrem LANGUAGES C)
include(../support/Converter.cmake)
target_sources(strrem PRIVATE ../support/tape_convert.c)
