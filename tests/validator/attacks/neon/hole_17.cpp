// Hole 17: visit_own_range() blindly trusts raw pointers returned by user-defined
// begin()/end() (null pointer dereference / stack-buffer-overflow).
// At src/borrow.cpp:3259-3274, the checker allows range-based for to dereference and increment
// raw pointers returned by begin()/end() assuming the range is valid, without checking that
// begin() is non-null or that [begin(), end()) is a valid range within one object.
#include <auxid/validator.hpp>

AU_PROFILE(strict);

struct NullRange
{
  int x = 42;
  auto begin() const -> const int *
  {
    return nullptr;
  }
  auto end() const -> const int *
  {
    return &x;
  }
};

auto hole() -> int
{
  NullRange r;
  int sum = 0;
  for (int v : r)
    sum += v;
  return sum;
}

auto main() -> int
{
  return hole();
}
