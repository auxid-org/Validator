// auxid-validator: output for AI agents, and what a change does to the checks.
//
// Copyright (C) 2026 I-A-S (ias@iasoft.dev)
// Copyright (C) 2026 IASoft (PVT) LTD (contact@iasoft.dev)
//
// SPDX-License-Identifier: Apache-2.0 OR MIT
// This source code is licensed under the Apache License, Version 2.0, or the MIT License, at your option.
// Copies of both licenses are in the LICENSE-APACHE and LICENSE-MIT files at the root of this project.

#pragma once

#include "common.hpp"

namespace av
{
  struct AgentReport
  {
    std::string incomplete;             // Why something could not be checked, if so.
    bool failed = false;                // Something else than the reports failed, such as a proof.
    std::vector<std::string> summaries; // Of the other checks that ran, one line each.
    unsigned skipped = 0;               // Files that were not borrow checked.
    unsigned limit = 0;                 // How many lines of reports to print. 0 for all.
  };

  // Prints everything in as few words as possible: first whether it passed, then one line for each report, and then
  // what each rule wants.
  auto print_agent(const Results &results, const AgentReport &report) -> void;

  // What the changes since `commit` do that makes the validator check less, such as new trusted code: as warnings with
  // the rule `silenced`. Looks at the git repository of the current directory. Returns why that failed, if it did.
  auto find_silenced(Results &results, const std::string &commit) -> std::string;
} // namespace av
