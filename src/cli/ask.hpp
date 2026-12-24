// auxid: questions to the person at the terminal.
//
// Copyright (C) 2026 I-A-S (ias@iasoft.dev)
// Copyright (C) 2026 IASoft (PVT) LTD (contact@iasoft.dev)
//
// SPDX-License-Identifier: Apache-2.0 OR MIT
// This source code is licensed under the Apache License, Version 2.0, or the MIT License, at your option.
// Copies of both licenses are in the LICENSE-APACHE and LICENSE-MIT files at the root of this project.

#pragma once

#include <functional>
#include <optional>
#include <string>
#include <vector>

namespace cli
{
  // Whether somebody is there to answer: not for agents, scripts and CI.
  auto can_ask() -> bool;

  struct Choice
  {
    std::string label;
    std::string note;
  };

  // Nothing if the person gave up, with Escape or Ctrl+C. The terminal is as before then.
  // `wrong` says what is wrong with an answer, or nothing.
  auto ask_text(const std::string &question, const std::string &hint, const std::string &before,
                const std::function<std::string(const std::string &)> &wrong) -> std::optional<std::string>;
  auto ask_choice(const std::string &question, const std::vector<Choice> &choices, size_t at = 0)
      -> std::optional<size_t>;
  auto ask_yes(const std::string &question, bool yes = true) -> std::optional<bool>;
} // namespace cli
