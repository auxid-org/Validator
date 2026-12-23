// auvld: what differs between operating systems.
//
// Copyright (C) 2026 I-A-S (ias@iasoft.dev)
// Copyright (C) 2026 IASoft (PVT) LTD (contact@iasoft.dev)
//
// SPDX-License-Identifier: Apache-2.0 OR MIT
// This source code is licensed under the Apache License, Version 2.0, or the MIT License, at your option.
// Copies of both licenses are in the LICENSE-APACHE and LICENSE-MIT files at the root of this project.

#pragma once

#include <llvm/ADT/StringRef.h>

#include <optional>
#include <string>
#include <vector>

namespace av
{
#if defined(_WIN32)
  constexpr const char *EXE = ".exe";
#else
  constexpr const char *EXE = "";
#endif

  auto set_env(const char *name, const std::string &value) -> void;

  // The part of a path after the last separator.
  auto file_name(llvm::StringRef path) -> std::string;

  // The program itself if it is given with a directory, or else where PATH has it. Nothing if it is not there.
  auto find_program(const std::string &program) -> std::optional<std::string>;
} // namespace av
