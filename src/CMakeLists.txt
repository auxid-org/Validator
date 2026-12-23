# auvld: The Auxid Validator.
#
# Copyright (C) 2026 I-A-S (ias@iasoft.dev)
# Copyright (C) 2026 IASoft (PVT) LTD (contact@iasoft.dev)
#
# SPDX-License-Identifier: Apache-2.0 OR MIT
# This source code is licensed under the Apache License, Version 2.0, or the MIT License, at your option.
# Copies of both licenses are in the LICENSE-APACHE and LICENSE-MIT files at the root of this project.

add_executable(auvld cpp/main.cpp)

target_sources(auvld
    PRIVATE FILE_SET project_modules TYPE CXX_MODULES
        BASE_DIRS "${CMAKE_CURRENT_LIST_DIR}/modules"
        FILES
            modules/auvld.cppm
)

target_link_libraries(auvld PRIVATE libauxid)
set_target_properties(auvld PROPERTIES CXX_SCAN_FOR_MODULES ON)
