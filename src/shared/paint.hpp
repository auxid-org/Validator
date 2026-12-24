// auxid: colors for people. Every tool looks the same.
//
// Copyright (C) 2026 I-A-S (ias@iasoft.dev)
// Copyright (C) 2026 IASoft (PVT) LTD (contact@iasoft.dev)
//
// SPDX-License-Identifier: Apache-2.0 OR MIT
// This source code is licensed under the Apache License, Version 2.0, or the MIT License, at your option.
// Copies of both licenses are in the LICENSE-APACHE and LICENSE-MIT files at the root of this project.

#pragma once

#include <llvm/ADT/StringRef.h>

#include <string>

namespace av
{
  enum class Color
  {
    Red,
    Green,
    Yellow,
    Cyan,
    Bold,
    Dim
  };

  // The text in this color, for outs(), or for errs() with `error`. Plain if that is no terminal, or with NO_COLOR.
  auto paint(Color color, llvm::StringRef text, bool error = false) -> std::string;
  // A sign, if the terminal can show it, or else plain letters.
  auto sign(const char *nice, const char *plain) -> const char *;

  // One line at the bottom that says what goes on now. It is gone when this is. Only drawn if errs() is a terminal.
  class Progress
  {
    bool m_drawn = false;

public:
    Progress() = default;
    ~Progress();
    Progress(const Progress &) = delete;
    auto operator=(const Progress &) -> Progress & = delete;

    static auto is_shown() -> bool;
    auto show(llvm::StringRef text) -> void;
    auto clear() -> void;
  };
} // namespace av
