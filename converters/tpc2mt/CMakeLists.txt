cmake_minimum_required(VERSION 3.23)
project(tpc2mt LANGUAGES C)
include(../support/Converter.cmake)
target_sources(tpc2mt PRIVATE ../support/tape_convert.c ../support/tpc_read.c)
