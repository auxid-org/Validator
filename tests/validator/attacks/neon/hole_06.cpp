// Hole 06: eval_std() for *_ordering comparisons returns after evaluating only the first
// *_ordering operand, skipping the other operand completely (heap-use-after-free).
// At src/borrow.cpp:2143-2149, the loop assumes the other side is a literal 0 and returns
// on the first *_ordering argument. In operator==(strong_ordering, strong_ordering),
// the second argument is never evaluated by the checker.
#include <auxid/validator.hpp>
#include <compare>
#include <vector>

AU_PROFILE(strict);

auto push_many(std::vector<int> &v) -> int
{
  for (int i = 0; i < 100; ++i)
    v.push_back(i);
  return 1;
}

auto hole() -> int
{
  std::vector<int> v{42};
  int &r = v[0];
  bool eq = ((1 <=> 2) == (push_many(v), 1 <=> 2));
  return eq ? r : 0;
}

auto main() -> int
{
  return hole() == 42 ? 0 : 1;
}
