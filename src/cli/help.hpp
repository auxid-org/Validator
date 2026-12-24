// auxid: the manual, and the documentation of Auxid itself.
//
// Copyright (C) 2026 I-A-S (ias@iasoft.dev)
// Copyright (C) 2026 IASoft (PVT) LTD (contact@iasoft.dev)
//
// SPDX-License-Identifier: Apache-2.0 OR MIT
// This source code is licensed under the Apache License, Version 2.0, or the MIT License, at your option.
// Copies of both licenses are in the LICENSE-APACHE and LICENSE-MIT files at the root of this project.

#pragma once

#include "project.hpp"

namespace cli
{
  // `auxid help <words>`: a section of the docs, a rule, or a declaration of the library. An exit code.
  auto help(const Args &given) -> int;
} // namespace cli
