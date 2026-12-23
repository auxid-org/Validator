// auvld: The Auxid Validator.
//
// Copyright (C) 2026 I-A-S (ias@iasoft.dev)
// Copyright (C) 2026 IASoft (PVT) LTD (contact@iasoft.dev)
//
// SPDX-License-Identifier: Apache-2.0 OR MIT
// This source code is licensed under the Apache License, Version 2.0, or the MIT License, at your option.
// Copies of both licenses are in the LICENSE-APACHE and LICENSE-MIT files at the root of this project.

#include <iostream>

import auvld;

using namespace au;

auto main() -> int
{
    auxid::MainThreadGuard _main_thread_guard;
    std::cout << "Hello from auvld!\n";
    return 0;
}
