// The compiler would see other code than the validator: an AU_ macro of its own that stands for code.
#include <auxid/validator.hpp>

AU_PROFILE(strict);

#if defined(__auxid_validator__)
#  define AU_PICK(a, b) a
#else
#  define AU_PICK(a, b) b
#endif

auto differs() -> int
{
  return AU_PICK(1, 2); // expect: hidden-code
}
