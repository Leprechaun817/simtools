cmake_minimum_required(VERSION 3.23)
project(strsub LANGUAGES C)
include(../support/Converter.cmake)
target_sources(strsub PRIVATE ../support/tape_convert.c)
