// auxid: changes the inputs of the cases, and looks for what the program does wrong on them.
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
  struct FuzzOptions
  {
    std::string against; // A command. It gets the same arguments, files and input, and has to print the same.
    unsigned seconds = 20;
    unsigned seed = 1;
    bool agent = false;
  };

  // Without a program to compare with, it finds crashes, runs that do not end, and output that differs between two
  // runs. The project is in the current directory. An exit code: 0 if nothing was found.
  auto fuzz(const Program &program, const FuzzOptions &o) -> int;
} // namespace cli
