// auxid: says where a program spends its time and its memory.
//
// Copyright (C) 2026 I-A-S (ias@iasoft.dev)
// Copyright (C) 2026 IASoft (PVT) LTD (contact@iasoft.dev)
//
// SPDX-License-Identifier: Apache-2.0 OR MIT
// This source code is licensed under the Apache License, Version 2.0, or the MIT License, at your option.
// Copies of both licenses are in the LICENSE-APACHE and LICENSE-MIT files at the root of this project.

#pragma once

#include "project.hpp"

#include <cstdint>

namespace cli
{
  struct ProfileOptions
  {
    bool memory = false;
    bool agent = false;
    unsigned seconds = 0; // 0 is until the program ends.
    size_t most = 10;     // This many functions, and lines.
  };

  // Runs the program with these arguments in the directory `from`, and then says what took long. An exit code.
  auto profile(const Project &p, const std::filesystem::path &program, const Args &args, const ProfileOptions &o,
               const std::filesystem::path &from) -> int;
} // namespace cli
