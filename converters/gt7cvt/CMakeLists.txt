cmake_minimum_required(VERSION 3.23)
project(gt7cvt LANGUAGES C)
include(../support/Converter.cmake)
target_sources(gt7cvt PRIVATE ../support/tape_convert.c)
