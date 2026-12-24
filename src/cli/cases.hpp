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

#include <llvm/Support/Program.h>

namespace cli
{
  struct Program
  {
    std::string name;
    std::filesystem::path file;
  };

  // One run of a program: what it gets, and what it should do.
  struct Case
  {
    std::string place; // file:line
    std::string name;
    std::string program;
    Args args;
    std::vector<std::pair<std::string, std::string>> files;
    std::string in;
    std::optional<std::string> out;
    std::optional<std::string> err;
    std::optional<int> exit;
  };

  // What a program did.
  struct Outcome
  {
    int code = 0;
    bool crashed = false;
    bool endless = false;
    std::string why; // It crashed, or could not be started: then the code is -1.
    std::string out;
    std::string err;
  };

  // A run that has started. Each has a folder of its own, which ends with it.
  class Running
  {
public:
    // The command is a program with its first arguments, and those of the case come after them.
    Running(const Case &c, const Args &command, unsigned seconds);
    Running(const Running &) = delete;
    auto operator=(const Running &) -> Running & = delete;
    ~Running();

    // Waits for the end. Only once.
    auto end() -> Outcome;

private:
    std::filesystem::path m_dir;
    llvm::sys::ProcessInfo m_process;
    unsigned m_seconds;
    Outcome m_outcome;
  };

  struct Cases
  {
    size_t written = 0; // In all files, whatever was asked for.
    size_t ran = 0;
    size_t failed = 0;
    bool broken = false; // A file could not be read, and the message is printed.
  };

  inline constexpr const char *CASES = "tests/cases";

  // All that are written. If a file is not as it should be, `why` says so.
  auto all_cases(std::string &why) -> std::vector<Case>;
  // How a text stands in a case after `--- <what>`, with a line break at its end. Escaped if it has to be.
  auto written(llvm::StringRef what, llvm::StringRef text) -> std::string;
  // One line for people, without anything invisible. Starts near `from` if it is long.
  auto shown(llvm::StringRef line, size_t from) -> std::string;

  // Runs the cases in tests/cases/*.txt of the project in the current directory, and prints what is wrong. With names,
  // only those that have one of them in their own name or in that of their file. A case that names no program runs
  // `usual`, which may be missing.
  auto run_cases(const std::vector<Program> &programs, const Program *usual, const Args &names, unsigned seconds = 10)
      -> Cases;
} // namespace cli
