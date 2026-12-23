#include <@NAME@/@NAME@.hpp>
#include <auxid/macros.hpp>

import auxid;
import auxid.test;

using namespace au;

namespace
{
  struct SampleBlock final : test::Block
  {
    [[nodiscard]] auto get_name() const -> const char * override
    {
      return "@NAME@::sample";
    }

    auto declare_tests() -> void override
    {
      add_test("twice", [this]() -> bool { return test_twice(); });
    }

    auto test_twice() -> bool
    {
      return check_eq(@NAME@::twice(21), 42, "twice(21)");
    }
  };

  // SAFETY: only adds to a list that is made when it is first used, so the order of globals does not matter.
  AU_UNSAFE const test::AutoRegister<SampleBlock> _registered;
} // namespace
