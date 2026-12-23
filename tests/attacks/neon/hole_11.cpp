// Hole 11: std::initializer_list is modelled as holding no borrows, allowing dangling
// backing arrays (stack-use-after-scope / stack-use-after-return).
// At src/borrow.cpp:70-170, initializer_list is in is_modelled() but not is_view(), so
// slots_of(std::initializer_list<int>) is empty; and CXXStdInitializerListExpr (line 1280)
// creates no temporary root for the compiler-generated backing array.
#include <auxid/validator.hpp>
#include <initializer_list>
#include <vector>

AU_PROFILE(strict);

auto hole() -> int
{
  std::initializer_list<int> il;
  {
    std::initializer_list<int> inner = {10, 20, 30, 40};
    il = inner;
  }
  std::vector<int> v(il);
  return v[0];
}

auto main() -> int
{
  return hole() == 10 ? 0 : 1;
}
