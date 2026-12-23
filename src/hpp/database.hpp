// auvld: which files a build compiles.
//
// Copyright (C) 2026 I-A-S (ias@iasoft.dev)
// Copyright (C) 2026 IASoft (PVT) LTD (contact@iasoft.dev)
//
// SPDX-License-Identifier: Apache-2.0 OR MIT
// This source code is licensed under the Apache License, Version 2.0, or the MIT License, at your option.
// Copies of both licenses are in the LICENSE-APACHE and LICENSE-MIT files at the root of this project.

#pragma once

#include <set>
#include <string>

namespace av
{
  // The files in the compile_commands.json of a build directory. None if it cannot be read, and then `why` says so.
  auto compiled_files(const std::string &build, std::string &why) -> std::set<std::string>;
} // namespace av
