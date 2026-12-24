// auxid-validator: likely bugs that Clang finds, for --hints.
//
// Copyright (C) 2026 I-A-S (ias@iasoft.dev)
// Copyright (C) 2026 IASoft (PVT) LTD (contact@iasoft.dev)
//
// SPDX-License-Identifier: Apache-2.0 OR MIT
// This source code is licensed under the Apache License, Version 2.0, or the MIT License, at your option.
// Copies of both licenses are in the LICENSE-APACHE and LICENSE-MIT files at the root of this project.

#pragma once

#include "common.hpp"

namespace av
{
  // How the build compiles a file.
  struct HintCommand
  {
    std::string file;
    std::string directory;
    std::vector<std::string> args; // With the compiler first.
  };

  struct HintResult
  {
    bool ran; // False if a file could not be looked at.
    std::string summary;
  };

  // Adds what Clang finds in the project's files to `results`, as warnings.
  auto find_hints(Results &results, const std::vector<HintCommand> &commands, const std::string &compiler)
      -> HintResult;
} // namespace av
