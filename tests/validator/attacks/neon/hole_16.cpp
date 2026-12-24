// Hole 16: visit_own_range() never evaluates end() (or the loop condition), allowing a
// mutating end() to invalidate the iterator returned by begin() (heap-use-after-free).
// At src/borrow.cpp:3233-3296, visit_own_range() checks relied_on(last) on end(), borrows
// the range using only `!first->isConst()`, and only evaluates begin->getInit(), completely
// ignoring end->getInit().
#include <auxid/validator.hpp>
#include <vector>

AU_PROFILE(strict);

struct MutEndRange
{
  std::vector<int> v;
  MutEndRange()
  {
    v.push_back(42);
  }
  auto begin() const -> const int *
  {
    return v.data();
  }
  auto end() -> const int *
  {
    for (int i = 0; i < 100; ++i)
      v.push_back(i);
    return v.data();
  }
};

auto hole() -> int
{
  MutEndRange r;
  int sum = 0;
  for (int x : r)
    sum += x;
  return sum;
}

auto main() -> int
{
  return hole();
}
