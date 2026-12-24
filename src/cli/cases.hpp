// auxid: runs a program on written inputs, and compares what it prints with what was expected.
//
// Copyright (C) 2026 I-A-S (ias@iasoft.dev)
// Copyright (C) 2026 IASoft (PVT) LTD (contact@iasoft.dev)
//
// SPDX-License-Identifier: Apache-2.0 OR MIT
// This source code is licensed under the Apache License, Version 2.0, or the MIT License, at your option.
// Copies of both licenses are in the LICENSE-APACHE and LICENSE-MIT files at the root of this project.
#pragma once

#include "project.hpp"

namespace cli
{
  struct Program
  {
    std::string name;
    std::filesystem::path file;
  };

  struct Cases
  {
    size_t written = 0; // In all files, whatever was asked for.
    size_t ran = 0;
    size_t failed = 0;
    bool broken = false; // A file could not be read, and the message is printed.
  };

  inline constexpr const char *CASES = "tests/cases";

  // Runs the cases in tests/cases/*.txt of the project in the current directory, and prints what is wrong. With names,
  // only those that have one of them in their own name or in that of their file. A case that names no program runs
  // `usual`, which may be missing.
  auto run_cases(const std::vector<Program> &programs, const Program *usual, const Args &names) -> Cases;
} // namespace cli
