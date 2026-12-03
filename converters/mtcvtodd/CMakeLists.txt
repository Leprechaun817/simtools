cmake_minimum_required(VERSION 3.23)
project(mtcvtodd LANGUAGES C)
include(../support/Converter.cmake)
target_sources(mtcvtodd PRIVATE ../support/tape_convert.c)
