# auxid: The command line tools of Auxid.
#
# Copyright (C) 2026 I-A-S (ias@iasoft.dev)
# Copyright (C) 2026 IASoft (PVT) LTD (contact@iasoft.dev)
#
# SPDX-License-Identifier: Apache-2.0 OR MIT
# This source code is licensed under the Apache License, Version 2.0, or the MIT License, at your option.
# Copies of both licenses are in the LICENSE-APACHE and LICENSE-MIT files at the root of this project.

# What every tool needs.
add_library(auxid_shared STATIC
    shared/database.cpp
    shared/rules.cpp
    shared/system.cpp
)
target_include_directories(auxid_shared PUBLIC shared)

# libauxid brings the compiler flags of Rigid C++, such as -fno-exceptions and checked arithmetic.
target_link_libraries(auxid_shared PUBLIC libauxid auxid::clang)
target_compile_options(auxid_shared PUBLIC -Wall -Wextra)
target_compile_definitions(auxid_shared PUBLIC
    AUXID_CLANG="${CMAKE_CXX_COMPILER}"
    AUXID_ROOT_DIR="${auxid_cli_ROOT}"
)
if(WIN32)
    target_compile_definitions(auxid_shared PUBLIC _CRT_SECURE_NO_WARNINGS) # For getenv.
endif()

# A tool is one program. All of them go into the same directory, where they find each other.
function(auxid_add_tool name)
    add_executable(${name} ${ARGN})
    target_link_libraries(${name} PRIVATE auxid_shared)
    if(WIN32)
        target_sources(${name} PRIVATE "${auxid_cli_ROOT}/src/shared/utf8.manifest")
    endif()
endfunction()

add_subdirectory(validator)
add_subdirectory(migrate)
add_subdirectory(cli)
