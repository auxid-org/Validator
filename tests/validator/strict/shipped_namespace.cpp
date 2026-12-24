// The compiler would see other code than the validator: what is declared in au::validator.
#include <auxid/validator.hpp>
#include <type_traits>

namespace au
{
  constexpr auto assert_(int) -> char
  {
    return 'a';
  }
} // namespace au

AU_PROFILE(strict);

namespace au::validator // expect: hidden-code
{
  constexpr bool K = std::is_void_v<decltype(assert_(0))>;
}
