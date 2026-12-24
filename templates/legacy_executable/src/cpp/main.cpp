#include <@NAME@/@NAME@.hpp>

import auxid;

using namespace au;

auto main() -> int
{
  auxid::MainThreadGuard guard;
  Logger &log = auxid::get_thread_logger();
  log.info("Hello from {}! Twice 21 is {}.", "@NAME@", @NAME@::twice(21));
  return 0;
}
