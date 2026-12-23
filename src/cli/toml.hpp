// auxid: reads the part of TOML that a project file needs.
//
// Copyright (C) 2026 I-A-S (ias@iasoft.dev)
// Copyright (C) 2026 IASoft (PVT) LTD (contact@iasoft.dev)
//
// SPDX-License-Identifier: Apache-2.0 OR MIT
// This source code is licensed under the Apache License, Version 2.0, or the MIT License, at your option.
// Copies of both licenses are in the LICENSE-APACHE and LICENSE-MIT files at the root of this project.

#pragma once

#include <optional>
#include <string>
#include <vector>

namespace cli
{
  // One `key = value`. A value is a text, or a list of texts.
  struct Setting
  {
    std::string table; // The [table] it is in.
    std::string key;
    std::vector<std::string> values;
    bool is_list = false;
    int line = 0;
  };

  // What it accepts means the same to every other reader of TOML. The rest of TOML, such as numbers, dates and
  // tables in tables, is refused and not ignored. If it fails, `why` starts with the line number.
  auto read_toml(const std::string &text, std::string &why) -> std::optional<std::vector<Setting>>;
} // namespace cli
