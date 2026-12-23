#include <@NAME@/@NAME@.hpp>

#include <emscripten.h>

import auxid;

using namespace au;

namespace
{
  bool g_ready = false;
} // namespace

extern "C"
{
  EMSCRIPTEN_KEEPALIVE auto @PREFIX@_init() -> i32
  {
    if (!g_ready)
    {
      auxid::initialize_main_thread();
      g_ready = true;
    }
    return 0;
  }

  EMSCRIPTEN_KEEPALIVE auto @PREFIX@_twice(i32 value) -> f64
  {
    return static_cast<f64>(@NAME@::twice(value));
  }
}
