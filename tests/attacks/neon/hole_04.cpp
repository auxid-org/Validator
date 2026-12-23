// Hole 04: Checker::eval_member() skips evaluating e->getBase() for static const members
// and enum constants (heap-use-after-free, plus smuggling any banned construct).
// At src/borrow.cpp:1719-1728, when e->getMemberDecl() is a const VarDecl or EnumConstantDecl,
// eval_member() returns immediately without visiting e->getBase(), even though C++ evaluates
// the object expression in (expr).k for side effects.
#include <auxid/validator.hpp>
#include <vector>

AU_PROFILE(strict);

auto push_many(std::vector<int> &v) -> int
{
  for (int i = 0; i < 100; ++i)
    v.push_back(i);
  return 1;
}

struct Tag
{
  static constexpr int k = 0;
};

auto hole() -> int
{
  std::vector<int> v{42};
  int &r = v[0];
  Tag t;
  int z = (push_many(v), t).k;
  return r + z;
}

auto main() -> int
{
  return hole() == 42 ? 0 : 1;
}
