# auvld: The Auxid Validator.
#
# Copyright (C) 2026 I-A-S (ias@iasoft.dev)
# Copyright (C) 2026 IASoft (PVT) LTD (contact@iasoft.dev)
#
# SPDX-License-Identifier: Apache-2.0 OR MIT
# This source code is licensed under the Apache License, Version 2.0, or the MIT License, at your option.
# Copies of both licenses are in the LICENSE-APACHE and LICENSE-MIT files at the root of this project.

add_executable(auvld
    cpp/main.cpp
    cpp/agent.cpp
    cpp/arithmetic.cpp
    cpp/borrow.cpp
    cpp/callers.cpp
    cpp/common.cpp
    cpp/compliance.cpp
    cpp/exits.cpp
    cpp/failures.cpp
    cpp/hints.cpp
    cpp/inputs.cpp
    cpp/lean.cpp
    cpp/link.cpp
    cpp/modules.cpp
    cpp/promises.cpp
    cpp/rules.cpp
    cpp/sanitize.cpp
    cpp/system.cpp
    cpp/threads.cpp
    cpp/written.cpp
)

target_include_directories(auvld PRIVATE hpp)

# libauxid brings the compiler flags of Rigid C++, such as -fno-exceptions and checked arithmetic.
target_link_libraries(auvld PRIVATE libauxid auvld::clang)
target_compile_options(auvld PRIVATE -Wall -Wextra)
if(WIN32)
    target_sources(auvld PRIVATE auvld.manifest)
    target_compile_definitions(auvld PRIVATE _CRT_SECURE_NO_WARNINGS) # For getenv.
endif()

# auvld parses code with the headers that Clang itself brings, such as stddef.h.
add_dependencies(auvld clang-resource-headers)

target_compile_definitions(auvld PRIVATE
    AUXID_CLANG="${CMAKE_CXX_COMPILER}"
    AUXID_ROOT_DIR="${auvld_ROOT}"
)

# These run auvld, which has to be in the same directory.
add_executable(auxid-migrate migrate/main.cpp migrate/compare.cpp migrate/fix.cpp migrate/remove.cpp cpp/rules.cpp)
add_executable(auxid cli/main.cpp cli/toml.cpp)

foreach(tool IN ITEMS auxid-migrate auxid)
    target_sources(${tool} PRIVATE cpp/database.cpp cpp/system.cpp)
    target_include_directories(${tool} PRIVATE hpp)
    target_link_libraries(${tool} PRIVATE libauxid auvld::clang)
    target_compile_options(${tool} PRIVATE -Wall -Wextra)
    target_compile_definitions(${tool} PRIVATE
        AUXID_CLANG="${CMAKE_CXX_COMPILER}"
        AUXID_ROOT_DIR="${auvld_ROOT}"
    )
    if(WIN32)
        target_sources(${tool} PRIVATE auvld.manifest)
        target_compile_definitions(${tool} PRIVATE _CRT_SECURE_NO_WARNINGS)
    endif()
endforeach()

add_dependencies(auxid-migrate auvld)
add_dependencies(auxid auvld auxid-migrate)
