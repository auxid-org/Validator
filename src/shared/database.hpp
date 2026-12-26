// auxid: which files a build compiles.
//
// Copyright (C) 2026 I-A-S (ias@iasoft.dev)
// Copyright (C) 2026 IASoft (PVT) LTD (contact@iasoft.dev)
//
// SPDX-License-Identifier: Apache-2.0 OR MIT
// This source code is licensed under the Apache License, Version 2.0, or the MIT License, at your option.
// Copies of both licenses are in the LICENSE-APACHE and LICENSE-MIT files at the root of this project.

#pragma once

#include <optional>
#include <set>
#include <string>
#include <vector>

namespace av
{
  // The files that a build directory compiles: those in its compile_commands.json, or else what Ninja knows. None if
  // there is neither, and then `why` says so.
  auto compiled_files(const std::string &build, std::string &why) -> std::set<std::string>;

  // The C++ files that Ninja compiles there, for a build without a compile_commands.json.
  auto files_of_ninja(const std::string &build) -> std::set<std::string>;

  // Makes one compile_commands.json for these build directories, together with what Ninja knows and CMake leaves out of
  // it. Returns the temporary directory with it, or an empty text if the one of the only build has everything.
  auto join_builds(const std::vector<std::string> &builds, std::string &why) -> std::optional<std::string>;
} // namespace av
