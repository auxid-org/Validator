#include <iostream>

import auvld;

using namespace au;

auto main() -> int
{
    auxid::MainThreadGuard _main_thread_guard;
    std::cout << "Hello from auvld!\n";
    return 0;
}
