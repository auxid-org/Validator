// The compiler would see other code than the validator: a macro that is one argument for one of them, and none for the
// other.
#include <auxid/validator.hpp>

AU_PROFILE(strict);

#define COUNT(...) 0 __VA_OPT__(+1)

auto differs() -> int
{
  return COUNT(AU_NEEDS_SEND); // expect: hidden-code
}
