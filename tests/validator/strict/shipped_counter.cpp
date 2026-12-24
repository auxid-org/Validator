// The compiler would see other code than the validator: __COUNTER__ in an argument that only one of them expands.
#include <auxid/validator.hpp>

AU_PROFILE(strict);

auto differs(int n) -> int
{
  AU_REQUIRES(n > __COUNTER__);
  return __COUNTER__; // expect: hidden-code
}
