cmake_minimum_required(VERSION 3.23)
project(littcvt LANGUAGES C)
include(../support/Converter.cmake)
target_sources(littcvt PRIVATE ../support/tape_convert.c)
