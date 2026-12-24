cmake_minimum_required(VERSION 3.28)

project(@NAME@)
enable_testing()

if(CMAKE_CURRENT_SOURCE_DIR STREQUAL CMAKE_SOURCE_DIR)
    set(@NAME@_IS_TOP_LEVEL ON)
else()
    set(@NAME@_IS_TOP_LEVEL OFF)
endif()

set(@NAME@_ROOT "${CMAKE_CURRENT_LIST_DIR}" CACHE INTERNAL "")

if(TARGET libauxid)
    message(STATUS "@NAME@: Using external LibAuxid provided by parent project")
else()
    message(STATUS "@NAME@: Building standalone, using local LibAuxid submodule")
    if(NOT EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/libauxid/CMakeLists.txt")
        message(FATAL_ERROR "LibAuxid submodule missing! Run: git submodule update --init --recursive")
    endif()
    add_subdirectory(libauxid)
endif()

auxid_setup_project()

include(cmake/find_deps.cmake)

add_subdirectory(src)

option(@NAME@_BUILD_TESTS "Build unit tests" ${@NAME@_IS_TOP_LEVEL})
if(@NAME@_BUILD_TESTS AND EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/tests/CMakeLists.txt")
    add_subdirectory(tests)
endif()

if(EMSCRIPTEN)
    add_subdirectory(wasm)
endif()
