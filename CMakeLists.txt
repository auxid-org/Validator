cmake_minimum_required(VERSION 3.28)

project(auvld)
enable_testing()

if(CMAKE_CURRENT_SOURCE_DIR STREQUAL CMAKE_SOURCE_DIR)
    set(auvld_IS_TOP_LEVEL ON)
else()
    set(auvld_IS_TOP_LEVEL OFF)
endif()

set(auvld_ROOT "${CMAKE_CURRENT_LIST_DIR}" CACHE INTERNAL "")

if(TARGET libauxid)
    message(STATUS "auvld: Using external LibAuxid provided by parent project")
else()
    message(STATUS "auvld: Building standalone, using local LibAuxid submodule")
    if(NOT EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/libauxid/CMakeLists.txt")
        message(FATAL_ERROR "LibAuxid submodule missing! Run: git submodule update --init --recursive")
    endif()
    add_subdirectory(libauxid)
endif()

auxid_setup_project()


include(cmake/find_deps.cmake)

add_subdirectory(src)

