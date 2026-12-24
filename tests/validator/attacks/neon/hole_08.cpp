// Hole 08: Checker::prune() omits m_captures from live roots, wiping out borrows stored
// in captured references across any branch/merge inside a lambda (heap-use-after-free).
// In run_lambda() (src/borrow.cpp:2583), captures are pushed to m_captures, not m_scopes.
// When an if-statement merges branches, prune() (src/borrow.cpp:1110-1137) only seeds `todo`
// from m_temporaries, m_scopes, and m_this, erasing m_state.values[out] before leave() checks it.
#include <auxid/validator.hpp>
#include <string>
#include <string_view>

AU_PROFILE(strict);

auto hole(bool c) -> char
{
  std::string_view out = "static";
  auto f = [&out](bool cond) -> void {
    std::string local = "temporary long string allocated on heap 1234567890";
    if (cond)
      out = local;
  };
  f(c);
  return out[0];
}

auto main() -> int
{
  return hole(true) == 't' ? 0 : 1;
}
