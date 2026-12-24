module;
#include <auxid/validator.hpp>
export module shapes;
AU_PROFILE(strict);

export namespace shapes
{
  auto first(const int &AU_IN(a) x, const int &AU_IN(b) y) -> const int &AU_IN(a);
}
