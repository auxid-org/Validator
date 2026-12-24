// Hole 05: CK_NullToPointer in Checker::eval_cast() skips evaluating its subexpression
// (heap-use-after-free).
// At src/borrow.cpp:1445, case CK_NullToPointer returns an empty pointer value without
// evaluating e->getSubExpr(). Any side effects in (expr, nullptr) converted to a pointer
// are completely ignored by the borrow checker.
#include <auxid/validator.hpp>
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
  const int *p = (push_many(v), nullptr);
  return p == nullptr ? r : 0;
}

auto main() -> int
{
  return hole() == 42 ? 0 : 1;
}
