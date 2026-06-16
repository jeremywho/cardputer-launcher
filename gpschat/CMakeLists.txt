cmake_minimum_required(VERSION 3.16)
# Reuse the launcher's vendored M5 component stack instead of duplicating it.
set(EXTRA_COMPONENT_DIRS "${CMAKE_CURRENT_LIST_DIR}/../components")
include($ENV{IDF_PATH}/tools/cmake/project.cmake)
project(gpschat)
