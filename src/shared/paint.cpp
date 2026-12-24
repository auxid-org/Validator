// auxid: colors for people. Every tool looks the same.
//
// Copyright (C) 2026 I-A-S (ias@iasoft.dev)
// Copyright (C) 2026 IASoft (PVT) LTD (contact@iasoft.dev)
//
// SPDX-License-Identifier: Apache-2.0 OR MIT
// This source code is licensed under the Apache License, Version 2.0, or the MIT License, at your option.
// Copies of both licenses are in the LICENSE-APACHE and LICENSE-MIT files at the root of this project.

#include "paint.hpp"

#include <llvm/Support/Process.h>
#include <llvm/Support/raw_ostream.h>

#include <cstdlib>

using llvm::StringRef;

namespace av
{
  namespace
  {
    auto variable(const char *name) -> StringRef
    {
      const char *value = std::getenv(name);
      return value ? value : "";
    }

    auto colored(bool error) -> bool
    {
      static const bool wanted = variable("NO_COLOR").empty() && variable("TERM") != "dumb";
      static const bool out = wanted && llvm::outs().is_displayed();
      static const bool err = wanted && llvm::errs().is_displayed();
      return error ? err : out;
    }
  } // namespace

  auto paint(Color color, StringRef text, bool error) -> std::string
  {
    static constexpr const char *CODES[] = {"31", "32", "33", "36", "1", "2"};
    if (!colored(error) || text.empty())
      return text.str();
    return std::string("\x1b[") + CODES[static_cast<int>(color)] + "m" + text.str() + "\x1b[0m";
  }

  auto sign(const char *nice, const char *plain) -> const char *
  {
    static const bool wide = [] {
      for (const char *name : {"LC_ALL", "LC_CTYPE", "LANG"})
        if (const StringRef value = variable(name); !value.empty())
          return value.contains_insensitive("utf-8") || value.contains_insensitive("utf8");
      return false;
    }();
    return wide ? nice : plain;
  }

  Progress::~Progress()
  {
    clear();
  }

  auto Progress::is_shown() -> bool
  {
    static const bool shown = llvm::errs().is_displayed() && variable("TERM") != "dumb" && variable("CI").empty();
    return shown;
  }

  auto Progress::show(StringRef text) -> void
  {
    if (!is_shown())
      return;
    // A line that is too long would go on to the next one, and stay there.
    const unsigned columns = llvm::sys::Process::StandardErrColumns();
    const size_t most = columns > 1 ? columns - 1 : 79;
    llvm::errs() << "\r\x1b[K" << paint(Color::Dim, text.take_front(most), true);
    m_drawn = true;
  }

  auto Progress::clear() -> void
  {
    if (m_drawn)
      llvm::errs() << "\r\x1b[K";
    m_drawn = false;
  }
} // namespace av
