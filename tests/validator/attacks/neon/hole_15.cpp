// Hole 15: Constant-initialized globals, static constexpr locals, and default member
// initializers bypass Checker::eval() and forbid_strings() (global-buffer-overflow / null deref).
// At src/borrow.cpp:2722-2728, 3706-3715, 3826-3829, constant-initialized statics/globals
// and default member initializers are skipped without running Checker::eval() or forbid_strings().
// Thus static constexpr std::string_view("hi", 10000) (or std::span) passes with 0 errors.
#include <auxid/validator.hpp>
#include <string_view>

AU_PROFILE(strict);

auto hole() -> char
{
  static constexpr char buf[2] = {'a', 'b'};
  static constexpr std::string_view g(buf, 100);
  return g[10];
}

auto main() -> int
{
  return hole() == 0 ? 0 : 1;
}
