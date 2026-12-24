// auxid-validator: checks code by running it with sanitizers.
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
  struct SanitizeOptions
  {
    std::string kinds;                   // address, undefined and thread, separated by commas.
    std::string build_dir;               // The project's CMake build directory. Empty for single files.
    std::vector<std::string> files;      // Without a project: what to build into one program,
    std::vector<std::string> flags;      // and how.
    std::vector<std::string> cmake_args; // Added when the project is configured.
    std::vector<std::string> ctest_args; // Added when its tests are run.
    std::string cases;                   // The program that runs the written cases of the project, or nothing.
    std::string keep_dir;                // Where to build, instead of a temporary directory that is removed.
    unsigned failures = 0;               // How often to run them again with a call that fails.
    unsigned orders = 0;                 // How often to run them again with threads in another order.
    unsigned seconds = 300;              // For each test, or for the program.
  };

  struct SanitizeResult
  {
    bool ran; // False if nothing could be built or run, so that nothing is known.
    std::string summary;
  };

  // Adds what the sanitizers report to `results`.
  auto sanitize(Results &results, const SanitizeOptions &options) -> SanitizeResult;
} // namespace av
