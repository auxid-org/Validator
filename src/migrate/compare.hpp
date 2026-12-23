// auxid-migrate: compares the machine code of a project before and after a change.
//
// Copyright (C) 2026 I-A-S (ias@iasoft.dev)
// Copyright (C) 2026 IASoft (PVT) LTD (contact@iasoft.dev)
//
// SPDX-License-Identifier: Apache-2.0 OR MIT
// This source code is licensed under the Apache License, Version 2.0, or the MIT License, at your option.
// Copies of both licenses are in the LICENSE-APACHE and LICENSE-MIT files at the root of this project.

#pragma once

#include <llvm/ADT/StringRef.h>

#include <map>
#include <optional>
#include <string>
#include <vector>

namespace migrate
{
  // Compiles every file that uses one of the changed ones before and after, and prints the result. `texts` has the
  // new text of each file, and `how` says what is new, as in "without them". Returns 0 if all is the same, 1 if not,
  // and 2 if something could not be compared. Lines must keep their numbers, because asserts and logs have them.
  auto compare_code(const std::string &build, unsigned jobs, const std::map<std::string, std::string> &texts,
                    const std::string &how) -> int;

  auto read(const std::string &file) -> std::optional<std::string>;
  auto write(const std::string &file, llvm::StringRef text) -> bool;
  auto counted(size_t n, const char *what) -> std::string;
  auto print_list(const std::vector<std::string> &lines) -> void;
} // namespace migrate
