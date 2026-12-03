cmake_minimum_required(VERSION 3.23)
project(noff LANGUAGES C)
include(../support/Converter.cmake)
target_sources(noff PRIVATE ../support/tape_convert.c)
