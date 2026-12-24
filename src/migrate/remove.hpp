// auxid-migrate: takes the annotations of the validator out of a project again.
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

namespace migrate
{
  struct Removal
  {
    std::string build;
    std::vector<std::string> paths;  // Files or folders. All of the project if empty.
    std::vector<std::string> others; // Files or folders of other libraries.
    bool write = false;              // Change the files, and not only say what would change.
    unsigned jobs = 0;
  };

  // 0 if all is well, 1 if the machine code would change, 2 if something could not be compared or written. Then
  // nothing is written.
  auto remove_annotations(const Removal &r) -> int;
} // namespace migrate
