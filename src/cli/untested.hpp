// auxid: says which code no test has run, with the coverage of Clang.
//
// Copyright (C) 2026 I-A-S (ias@iasoft.dev)
// Copyright (C) 2026 IASoft (PVT) LTD (contact@iasoft.dev)
//
// SPDX-License-Identifier: Apache-2.0 OR MIT
// This source code is licensed under the Apache License, Version 2.0, or the MIT License, at your option.
// Copies of both licenses are in the LICENSE-APACHE and LICENSE-MIT files at the root of this project.

#pragma once

#include "cases.hpp"

namespace cli
{
  struct UntestedOptions
  {
    bool wanted = false;
    std::string since; // Only what has changed since this commit. Empty for everything.
  };

  // What CMake has to read before the project, so that its programs count what they run.
  auto untested_settings() -> std::string;
  // Before the tests: where the programs write to, without what is there from the last time.
  auto start_counting(const std::filesystem::path &dir) -> bool;
  // After the tests: prints what they did not run. An exit code: untested code is no failure.
  auto show_untested(const Project &p, const std::vector<Program> &programs, const std::filesystem::path &dir,
                     const UntestedOptions &options) -> int;
} // namespace cli
