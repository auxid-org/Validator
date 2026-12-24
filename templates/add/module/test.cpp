#include <auxid/macros.hpp>

import auxid;
import auxid.test;
import @NAME@;

using namespace au;

namespace
{
  struct @CLASS@Block final : test::Block
  {
    [[nodiscard]] auto get_name() const -> const char * override
    {
      return "@NAME@::@FILE@";
    }

    auto declare_tests() -> void override
    {
      add_test("starts", [this]() -> bool { return test_starts(); });
    }

    auto test_starts() -> bool
    {
      @HERE@
    }
  };

  // SAFETY: only adds to a list that is made when it is first used, so the order of globals does not matter.
  AU_UNSAFE const test::AutoRegister<@CLASS@Block> _registered;
} // namespace
