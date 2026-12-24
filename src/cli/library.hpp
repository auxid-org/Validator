// auxid: finds declarations and their comments in the source of Auxid.
//
// Copyright (C) 2026 I-A-S (ias@iasoft.dev)
// Copyright (C) 2026 IASoft (PVT) LTD (contact@iasoft.dev)
//
// SPDX-License-Identifier: Apache-2.0 OR MIT
// This source code is licensed under the Apache License, Version 2.0, or the MIT License, at your option.
// Copies of both licenses are in the LICENSE-APACHE and LICENSE-MIT files at the root of this project.

#pragma once

#include <string>
#include <vector>

namespace cli
{
  struct Declaration
  {
    std::string scope; // As "au::containers::BasicString", or empty for a macro.
    std::string name;
    std::string text;    // Without its body.
    std::string comment; // What is written right above it, without the //.
    std::string file;
    int line = 0;
    bool is_class = false;
    std::string alias; // For `using name = alias<...>`, without the arguments.
  };

  // Everything public in one module interface or header. Reads tokens only, so it needs no build.
  auto declarations_in(const std::string &file, const std::string &text) -> std::vector<Declaration>;
} // namespace cli
