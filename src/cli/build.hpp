// auxid: compiles, tests and runs projects, with CMake and Ninja.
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
  // The part of a log that says what went wrong.
  auto print_end(const std::string &log) -> void;
  // Makes sure that there is one that the validator can read. Its own is configured with the compiler that the
  // validator was built with, and with the lifetimes in the modules. Everything is built, because modules and generated
  // files have to be up to date. With `quiet`, it does not say why it could not.
  auto prepare(Project &p, bool quiet = false) -> bool;
  // `auxid build`, `test` and `run`. An exit code, which is the one of the program for `run`.
  auto build(const std::string &command, const Args &given) -> int;
  // Runs the written cases with the programs that were built in this folder, for the sanitizers of the validator.
  auto run_cases_in(const std::string &folder) -> int;
} // namespace cli
