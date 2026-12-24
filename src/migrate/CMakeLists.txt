# auxid-migrate: Moves a project to Strict, and out again.
#
# Copyright (C) 2026 I-A-S (ias@iasoft.dev)
# Copyright (C) 2026 IASoft (PVT) LTD (contact@iasoft.dev)
#
# SPDX-License-Identifier: Apache-2.0 OR MIT
# This source code is licensed under the Apache License, Version 2.0, or the MIT License, at your option.
# Copies of both licenses are in the LICENSE-APACHE and LICENSE-MIT files at the root of this project.

auxid_add_tool(auxid-migrate
    compare.cpp
    fix.cpp
    main.cpp
    remove.cpp
)

# It runs the validator.
add_dependencies(auxid-migrate auxid-validator)
