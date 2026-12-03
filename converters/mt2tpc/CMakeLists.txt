cmake_minimum_required(VERSION 3.23)
project(mt2tpc LANGUAGES C)
include(../support/Converter.cmake)
target_sources(mt2tpc PRIVATE ../support/tape_convert.c)
