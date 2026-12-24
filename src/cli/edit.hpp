// auxid: replaces functions and renames things, and checks what came out.
//
// Copyright (C) 2026 I-A-S (ias@iasoft.dev)
// Copyright (C) 2026 IASoft (PVT) LTD (contact@iasoft.dev)
//
// SPDX-License-Identifier: Apache-2.0 OR MIT
// This source code is licensed under the Apache License, Version 2.0, or the MIT License, at your option.
// Copies of both licenses are in the LICENSE-APACHE and LICENSE-MIT files at the root of this project.

#pragma once

#include "project.hpp"

#include <functional>

namespace cli
{
  // Runs in the directory of the project. `from` is where the user is, and `validate` checks some files. The exit code
  // is 1 if the files were changed and something is wrong with the result, and 2 if nothing was changed.
  auto edit(Project &p, const std::string &validator, const Args &given, const std::filesystem::path &from,
            const std::function<int(Project &, const Args &)> &validate) -> int;
} // namespace cli
