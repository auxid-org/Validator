// auvld: what each rule wants, and how such code is usually fixed.
//
// Copyright (C) 2026 I-A-S (ias@iasoft.dev)
// Copyright (C) 2026 IASoft (PVT) LTD (contact@iasoft.dev)
//
// SPDX-License-Identifier: Apache-2.0 OR MIT
// This source code is licensed under the Apache License, Version 2.0, or the MIT License, at your option.
// Copies of both licenses are in the LICENSE-APACHE and LICENSE-MIT files at the root of this project.

#pragma once

#include <span>
#include <string_view>

namespace av
{
  struct Rule
  {
    std::string_view name;
    std::string_view why;
    std::string_view fix;
    // What to fix first, because other reports depend on it: 1 before 2 before the rest.
    int order = 3;
  };

  auto rules() -> std::span<const Rule>;
  auto find_rule(std::string_view name) -> const Rule *; // Null if there is none.
} // namespace av
