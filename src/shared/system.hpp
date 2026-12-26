// auxid: what differs between operating systems.
//
// Copyright (C) 2026 I-A-S (ias@iasoft.dev)
// Copyright (C) 2026 IASoft (PVT) LTD (contact@iasoft.dev)
//
// SPDX-License-Identifier: Apache-2.0 OR MIT
// This source code is licensed under the Apache License, Version 2.0, or the MIT License, at your option.
// Copies of both licenses are in the LICENSE-APACHE and LICENSE-MIT files at the root of this project.

#pragma once

#include <llvm/ADT/ArrayRef.h>
#include <llvm/ADT/StringRef.h>
#include <llvm/Support/Program.h>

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

  // What another tool printed. On Windows, many tools still use the system's old encoding, even for some lines only.
  auto to_utf8(llvm::StringRef text) -> std::string;

  // On Windows, false if this path has letters beyond ASCII. AddressSanitizer finds no line numbers there then.
  auto is_plain_path(const std::string &path) -> bool;

  // The part of a path after the last separator.
  auto file_name(llvm::StringRef path) -> std::string;

  // Whether this is the path of auxid/validator.hpp, which is ours and not checked. Windows also writes it with '\\'.
  auto is_own_header(llvm::StringRef path) -> bool;

  // A path as people write it: from the current directory if it is below that, without symbolic links, and with /.
  auto shorten(const std::string &file) -> std::string;

  // Whether a path from shorten() is not below the current directory: "/usr/include/a.h" or "C:/a.h".
  auto is_outside(llvm::StringRef file) -> bool;

  // Whether a path from shorten() has one of these in it, as whole names: "third_party/" or "src/old.cpp".
  auto is_in(llvm::StringRef file, const std::vector<std::string> &places) -> bool;

  // The words of a command as this system writes them. On Windows, a path in it can have '\\'.
  auto split_command(llvm::StringRef command) -> std::vector<std::string>;

  // Empties a file that a program will write to next. LLVM writes over what is there, and leaves the rest of it.
  auto start_log(const std::string &path) -> void;

  // The program itself if it is given with a directory, or else where PATH has it. Nothing if it is not there.
  auto find_program(const std::string &program) -> std::optional<std::string>;

  // llvm::sys::ExecuteAndWait. But when the time is over, on Windows this also ends what the program started itself.
  // The one that is known as `lean` only starts the real one, which would run on and keep its files open.
  auto run_limited(llvm::StringRef program, llvm::ArrayRef<llvm::StringRef> args,
                   llvm::ArrayRef<std::optional<llvm::StringRef>> redirects, unsigned seconds,
                   std::string *why = nullptr) -> int;

#if defined(_WIN32)
  // The same for a program that runs already.
  auto wait_limited(const llvm::sys::ProcessInfo &started, unsigned seconds, std::string *why) -> int;
#endif
} // namespace av
