cmake_minimum_required(VERSION 3.16.0)

set(EXTRA_COMPONENT_DIRS ${CMAKE_SOURCE_DIR}/components)

# Set before project() so ESP-IDF uses it instead of git describe
include(${CMAKE_SOURCE_DIR}/cmake/project_version.cmake)
treadlink_project_version(PROJECT_VER "${CMAKE_SOURCE_DIR}")
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${CMAKE_SOURCE_DIR}/VERSION")

include($ENV{IDF_PATH}/tools/cmake/project.cmake)
project(treadlink)
