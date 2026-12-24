// auxid-validator: builds the C++20 modules that the checked files need.
//
// Copyright (C) 2026 I-A-S (ias@iasoft.dev)
// Copyright (C) 2026 IASoft (PVT) LTD (contact@iasoft.dev)
//
// SPDX-License-Identifier: Apache-2.0 OR MIT
// This source code is licensed under the Apache License, Version 2.0, or the MIT License, at your option.
// Copies of both licenses are in the LICENSE-APACHE and LICENSE-MIT files at the root of this project.

#pragma once

#include <clang/Tooling/ArgumentsAdjusters.h>
#include <clang/Tooling/CompilationDatabase.h>
#include <llvm/Support/VirtualFileSystem.h>

#include <memory>
#include <string>
#include <vector>

namespace av
{
  // The modules of a project. The build's own are used if the validator can read them all, and they are up to date and
  // kept their annotations. Otherwise the validator compiles them to a temporary directory, which goes away with this
  // object, or to one where the next run finds them.
  class Modules
  {
public:
    // `extra` are the flags that the validator adds to every command. `keep_in` is empty, or a directory for the
    // modules that the validator compiles.
    Modules(const clang::tooling::CompilationDatabase &commands, const std::vector<std::string> &files,
            std::vector<std::string> extra, llvm::IntrusiveRefCntPtr<llvm::vfs::FileSystem> disk,
            const std::string &keep_in);
    ~Modules();
    Modules(const Modules &) = delete;
    auto operator=(const Modules &) -> Modules & = delete;

    // Points a command at the modules that were built here. Does nothing if there are none.
    auto adjust(const clang::tooling::CommandLineArguments &args, llvm::StringRef file, const std::string &directory,
                const std::string &object) const -> clang::tooling::CommandLineArguments;

    // How many were built here, and why. Empty if none.
    auto summary() const -> std::string;

    // Why some could not be compiled. That only matters if a file then fails, because an import can be inside an #if
    // that is off.
    auto failures() const -> const std::string &;

private:
    struct State;
    std::unique_ptr<State> m_state;
  };
} // namespace av
