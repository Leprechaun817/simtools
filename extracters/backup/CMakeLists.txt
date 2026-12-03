cmake_minimum_required(VERSION 3.23)
project(backup LANGUAGES C)
include(../../converters/support/Converter.cmake)
install(FILES backup.h backup.txt DESTINATION share/doc/backup)
