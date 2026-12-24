// auxid-migrate: writes the annotations that follow from the code.
//
// Copyright (C) 2026 I-A-S (ias@iasoft.dev)
// Copyright (C) 2026 IASoft (PVT) LTD (contact@iasoft.dev)
//
// SPDX-License-Identifier: Apache-2.0 OR MIT
// This source code is licensed under the Apache License, Version 2.0, or the MIT License, at your option.
// Copies of both licenses are in the LICENSE-APACHE and LICENSE-MIT files at the root of this project.

#pragma once

#include <functional>
#include <map>
#include <set>
#include <string>
#include <utility>
#include <vector>

namespace migrate
{
  struct Insertion
  {
    std::string file; // From the current directory.
    size_t offset;
    std::string text;

    auto operator<=>(const Insertion &) const = default;
  };

  // A missing lifetime, and what could be written. See Offer in common.hpp.
  struct Offered
  {
    std::string function; // Empty for a class.
    std::string about;    // The class.
    std::string lifetime;
    std::vector<Insertion> always;
    std::vector<std::vector<Insertion>> sources;
    std::vector<std::pair<std::string, std::vector<Insertion>>> results; // Of functions of the class, by their name.
  };

  // What the validator says about one compiled file.
  struct Reading
  {
    bool ok = false;
    std::string why;                                       // If not.
    std::map<std::string, std::set<std::string>> problems; // By function. With the file, but without lines.
    std::set<std::string> functions;                       // All that it looked at.
    std::set<std::string> files;                           // Of the project.
    std::vector<Offered> offers;
  };

  struct Fix
  {
    std::string build;
    std::vector<std::string> sources; // All compiled files.
    bool write = false;
    unsigned jobs = 0;
    size_t limit = 0; // Of lines to print. 0 for all.
    std::function<Reading(const std::string &source, const std::string &overlay)> read;
    // Those that can get AU_PROFILE(strict), and that were asked for.
    std::function<std::set<std::string>(const std::string &overlay)> ready;
  };

  // 0 if all is well, also if there was nothing to do. 1 if the machine code would change, 2 if it could not be
  // checked.
  auto write_annotations(const Fix &f) -> int;
} // namespace migrate
