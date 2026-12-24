#include <@NAME@/@NAME@.hpp>

import auxid;

using namespace au;

auto main() -> int
{
  auxid::MainThreadGuard guard;
  return io::print(String::format("Hello from {}! Twice 21 is {}.\n", "@NAME@", @NAME@::twice(21))).is_ok() ? 0 : 1;
}
