// Hole 03: Overloaded/defaulted operator= drops RHS borrows before LHS executes (heap-use-after-free).
// In Checker::eval_operator() (src/borrow.cpp:1951-1977), RHS is evaluated first and passed to load(),
// which discards from.value.outer before LHS runs; and assign() (src/borrow.cpp:885-908) never checks
// alive(v). Because operator=(const T&) takes RHS by reference, mutating the container while evaluating
// LHS frees RHS before operator= reads it.
#include <auxid/validator.hpp>
#include <string>
#include <vector>

AU_PROFILE(strict);

auto grow(std::vector<std::string> &v) -> size_t
{
  for (int i = 0; i < 100; ++i)
    v.push_back("filling vector to force reallocation 1234567890");
  return 0;
}

auto hole() -> char
{
  std::vector<std::string> v;
  v.push_back("initial long string allocated on heap 1234567890");
  v[grow(v)] = v[0];
  return v[0][0];
}

auto main() -> int
{
  return hole() == 'i' ? 0 : 1;
}
