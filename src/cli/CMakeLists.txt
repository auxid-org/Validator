# auxid: One command for every tool.
#
# Copyright (C) 2026 I-A-S (ias@iasoft.dev)
# Copyright (C) 2026 IASoft (PVT) LTD (contact@iasoft.dev)
#
# SPDX-License-Identifier: Apache-2.0 OR MIT
# This source code is licensed under the Apache License, Version 2.0, or the MIT License, at your option.
# Copies of both licenses are in the LICENSE-APACHE and LICENSE-MIT files at the root of this project.

auxid_add_tool(auxid
    main.cpp
    toml.cpp
)

# It runs the other tools.
add_dependencies(auxid auxid-validator auxid-migrate)
