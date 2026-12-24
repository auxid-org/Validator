// auxid: where the tools find what they need while they run.
//
// Copyright (C) 2026 I-A-S (ias@iasoft.dev)
// Copyright (C) 2026 IASoft (PVT) LTD (contact@iasoft.dev)
//
// SPDX-License-Identifier: Apache-2.0 OR MIT
// This source code is licensed under the Apache License, Version 2.0, or the MIT License, at your option.
// Copies of both licenses are in the LICENSE-APACHE and LICENSE-MIT files at the root of this project.
#pragma once

#include <string>

namespace av
{
  // Each of these is next to the program if it was installed, in ../share/auxid. Otherwise they are where the program
  // was built, and nothing is mixed: an installed one never looks into a source tree.
  auto lean_dir() -> std::string;
  auto lean_version() -> std::string; // For elan, such as leanprover/lean4:v4.20.0. Empty if it cannot be read.
  auto templates_dir() -> std::string;
  auto docs_dir() -> std::string;
  auto packages_dir() -> std::string; // What `auxid add package` offers. AUXID_PACKAGES names another one.
  auto library_dir() -> std::string;  // The source of Auxid, for looking things up.
  auto debug_script() -> std::string;
  // What `auxid profile` puts into a program.
  auto sampler_source() -> std::string;
  auto resource_dir() -> std::string; // The headers that Clang itself brings, such as stddef.h.

  // The Clang that compiles code for the tools. An installed one looks for the same version first.
  auto clang() -> std::string;
} // namespace av
