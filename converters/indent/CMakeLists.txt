cmake_minimum_required(VERSION 3.23)
project(indent LANGUAGES C)
include(../support/Converter.cmake)
target_sources(indent PRIVATE ../support/tape_convert.c)
