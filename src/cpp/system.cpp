// auvld: what differs between operating systems.
//
// Copyright (C) 2026 I-A-S (ias@iasoft.dev)
// Copyright (C) 2026 IASoft (PVT) LTD (contact@iasoft.dev)
//
// SPDX-License-Identifier: Apache-2.0 OR MIT
// This source code is licensed under the Apache License, Version 2.0, or the MIT License, at your option.
// Copies of both licenses are in the LICENSE-APACHE and LICENSE-MIT files at the root of this project.

#include "system.hpp"

#include <llvm/Support/Path.h>
#include <llvm/Support/Program.h>

#include <cstdlib>

namespace av
{
  auto set_env(const char *name, const std::string &value) -> void
  {
#if defined(_WIN32)
    ::_putenv_s(name, value.c_str());
#else
    ::setenv(name, value.c_str(), 1);
#endif
  }

  auto file_name(llvm::StringRef path) -> std::string
  {
    return llvm::sys::path::filename(path).str();
  }

  auto find_program(const std::string &program) -> std::optional<std::string>
  {
    if (llvm::sys::path::has_parent_path(program))
      return program;
    const auto found = llvm::sys::findProgramByName(program);
    return found ? std::optional(*found) : std::nullopt;
  }
} // namespace av
