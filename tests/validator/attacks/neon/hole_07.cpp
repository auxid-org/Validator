// Hole 07: Calling a lambda parameter inside a template fails to track stores into its
// captured references (heap-use-after-free).
// In Checker::call_lambda() (src/borrow.cpp:2630-2645), store_through() ignores negative
// region IDs (src/borrow.cpp:779), and because a ref-capturing lambda has a const operator(),
// the call does not write back to the lambda parameter, nor does leave() check const F& params.
// Thus a callee can pass its local string to a ref-capturing lambda, storing a dangling view in the caller.
#include <auxid/validator.hpp>
#include <string>
#include <string_view>

AU_PROFILE(strict);

template<typename F> auto invoke(const F &f) -> void
{
  std::string local = "temporary long string allocated on heap 1234567890";
  f(local);
}

auto hole() -> char
{
  std::string_view out = "static";
  auto setter = [&out](const std::string &s) -> void { out = s; };
  invoke(setter);
  return out[0];
}

auto main() -> int
{
  return hole() == 't' ? 0 : 1;
}
