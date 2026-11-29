cmake_minimum_required(VERSION 3.16)

project(MinepyonRT LANGUAGES C ASM)

set(CMAKE_INTERPROCEDURAL_OPTIMIZATION FALSE)

include("${CMAKE_CURRENT_LIST_DIR}/cmake/GeneratedCfg.cmake")
include("${CMAKE_CURRENT_LIST_DIR}/cmake/GeneratedSrc.cmake")
