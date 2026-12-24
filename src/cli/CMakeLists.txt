# auxid: One command for every tool.
#
# Copyright (C) 2026 I-A-S (ias@iasoft.dev)
# Copyright (C) 2026 IASoft (PVT) LTD (contact@iasoft.dev)
#
# SPDX-License-Identifier: Apache-2.0 OR MIT
# This source code is licensed under the Apache License, Version 2.0, or the MIT License, at your option.
# Copies of both licenses are in the LICENSE-APACHE and LICENSE-MIT files at the root of this project.

auxid_add_tool(auxid
    ask.cpp
    build.cpp
    cases.cpp
    create.cpp
    edit.cpp
    fuzz.cpp
    help.cpp
    library.cpp
    main.cpp
    packages.cpp
    profile.cpp
    project.cpp
    toml.cpp
    untested.cpp
)

# `auxid new` gives projects the Auxid that is built here. Without git, as in an archive of the source, the tag has to do.
set(library "${auxid_cli_ROOT}/libauxid")
file(STRINGS "${library}/CMakeLists.txt" library_version REGEX "^project\\(Auxid VERSION [0-9.]+")
string(REGEX REPLACE ".*VERSION ([0-9.]+).*" "\\1" library_version "${library_version}")
set(library_ref "v${library_version}")
if(EXISTS "${library}/.git")
    execute_process(COMMAND git -C "${library}" rev-parse HEAD
        OUTPUT_VARIABLE commit OUTPUT_STRIP_TRAILING_WHITESPACE ERROR_QUIET RESULT_VARIABLE failed)
    execute_process(COMMAND git -C "${library}" rev-parse --absolute-git-dir
        OUTPUT_VARIABLE git_dir OUTPUT_STRIP_TRAILING_WHITESPACE ERROR_QUIET)
    if(NOT failed)
        set(library_ref "${commit}")
        set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${git_dir}/HEAD")
    endif()
endif()
set_source_files_properties(main.cpp create.cpp PROPERTIES COMPILE_DEFINITIONS
    "AUXID_LIBRARY_VERSION=\"${library_version}\";AUXID_LIBRARY_REF=\"${library_ref}\"")

# `auxid profile` reads the debug info of programs.
target_link_libraries(auxid PRIVATE LLVMSymbolize)

# It runs the other tools.
add_dependencies(auxid auxid-validator auxid-migrate)
