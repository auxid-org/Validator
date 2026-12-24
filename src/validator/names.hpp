// auxid-validator: finds where something is declared and used, for `auxid edit`.
//
// Copyright (C) 2026 I-A-S (ias@iasoft.dev)
// Copyright (C) 2026 IASoft (PVT) LTD (contact@iasoft.dev)
//
// SPDX-License-Identifier: Apache-2.0 OR MIT
// This source code is licensed under the Apache License, Version 2.0, or the MIT License, at your option.
// Copies of both licenses are in the LICENSE-APACHE and LICENSE-MIT files at the root of this project.

#pragma once

#include <clang/Tooling/Tooling.h>
#include <llvm/Support/raw_ostream.h>

#include <memory>
#include <string>

namespace av
{
  // Collects everything that has the last name of `wanted`, such as "String::append", in every file that it runs on.
  // With `broken`, also in files that do not compile, as far as Clang understands them.
  class Names
  {
public:
    Names(const std::string &wanted, bool broken);
    ~Names();
    Names(const Names &) = delete;
    auto operator=(const Names &) -> Names & = delete;

    auto factory() -> clang::tooling::FrontendActionFactory &;

    // As JSON, which only `auxid edit` reads. Places are offsets in bytes.
    auto print(llvm::raw_ostream &out) const -> void;

private:
    struct State;
    std::unique_ptr<State> m_state;
  };
} // namespace av
