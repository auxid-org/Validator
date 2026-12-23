// Strict code may call this function through the base class, so a Legacy file may not replace it.
#include "trusted.hpp"

AU_PROFILE(legacy);

namespace legacy_override
{
  struct Pick : trusted::Pick
  {
    auto pick(const std::string &AU_IN(a) s) const -> const std::string &AU_IN(a) override // expect: profile
    {
      return s;
    }
  };
} // namespace legacy_override
