# auxid-validator: The Auxid Validator.
#
# Copyright (C) 2026 I-A-S (ias@iasoft.dev)
# Copyright (C) 2026 IASoft (PVT) LTD (contact@iasoft.dev)
#
# SPDX-License-Identifier: Apache-2.0 OR MIT
# This source code is licensed under the Apache License, Version 2.0, or the MIT License, at your option.
# Copies of both licenses are in the LICENSE-APACHE and LICENSE-MIT files at the root of this project.

auxid_add_tool(auxid-validator
    agent.cpp
    arithmetic.cpp
    believed.cpp
    borrow.cpp
    builds.cpp
    callers.cpp
    chain.cpp
    common.cpp
    compliance.cpp
    copies.cpp
    exceptions.cpp
    depth.cpp
    digits.cpp
    exits.cpp
    failures.cpp
    flags.cpp
    hints.cpp
    inputs.cpp
    lean.cpp
    link.cpp
    logic.cpp
    main.cpp
    modules.cpp
    names.cpp
    order.cpp
    promises.cpp
    ranges.cpp
    sanitize.cpp
    shipped.cpp
    tables.cpp
    threads.cpp
    written.cpp
)

# Clang's own checks, for logic.cpp.
target_link_libraries(auxid-validator PRIVATE
    clangTidyBugproneModule
    clangTidyMiscModule
    clangTidyReadabilityModule
    clangTidyUtils
    clangTidy
)

# The validator parses code with the headers that Clang itself brings, such as stddef.h.
add_dependencies(auxid-validator clang-resource-headers)

# ccache does not see that a file which comes in through #embed has changed. So the command says what is in it.
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/rules/library.txt")
file(SHA256 "${CMAKE_CURRENT_SOURCE_DIR}/rules/library.txt" _auxid_library_table)
set_source_files_properties(tables.cpp PROPERTIES
    COMPILE_DEFINITIONS "AUXID_LIBRARY_TABLE=\"${_auxid_library_table}\""
    OBJECT_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/rules/library.txt"
)
