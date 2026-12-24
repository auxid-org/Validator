// auxid-validator: compares the files of a program with each other.
//
// Copyright (C) 2026 I-A-S (ias@iasoft.dev)
// Copyright (C) 2026 IASoft (PVT) LTD (contact@iasoft.dev)
//
// SPDX-License-Identifier: Apache-2.0 OR MIT
// This source code is licensed under the Apache License, Version 2.0, or the MIT License, at your option.
// Copies of both licenses are in the LICENSE-APACHE and LICENSE-MIT files at the root of this project.

#pragma once

#include "common.hpp"

#include <clang/AST/Mangle.h>

#include <memory>

namespace av
{
  // Writes down what this unit declares, defines and assumes about others.
  auto record_unit(Unit &unit) -> void;

  // Writes down what is destroyed when the program ends, and what code reads.
  auto record_exits(Unit &unit) -> void;

  // Finds destructors of globals that read other globals too late, in a program made of these objects.
  auto check_exits(const Results &results, const std::set<unsigned> &objects) -> std::vector<Diagnostic>;

  // The names that the linker uses, but as on Linux and macOS on every system.
  auto names_for(clang::ASTContext &ctx) -> std::unique_ptr<clang::MangleContext>;
  auto symbol_name(const clang::NamedDecl *d, clang::MangleContext &mangler) -> std::string;

  // Compares the files that are linked together, and returns a line that says which were. `sources` has the source
  // file of every object file in the project.
  auto compare_files(Results &results, const Options &options, const std::string &build_dir,
                     const std::map<std::string, std::string> &sources) -> std::string;
} // namespace av
