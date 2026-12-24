// Hole 14: Iterator-pair raw-pointer constructors/methods bypass forbid_strings
// (null dereference / heap-buffer-overflow / global-buffer-overflow).
// At src/borrow.cpp:1878-1896, std::vector is not checked by forbid_strings() at all, so
// std::vector<int>(ptr1, ptr2) and v.assign(ptr1, ptr2) accept arbitrary raw pointers.
// In addition, forbid_strings() (src/borrow.cpp:1666-1682) allows two c_str() or two string
// literals (since the 2nd arg is not an integer), accepting std::string(s1.c_str(), s2.c_str()).
#include <auxid/validator.hpp>
#include <vector>

AU_PROFILE(strict);

auto hole() -> int
{
  const int a = 1;
  const int *p = nullptr;
  std::vector<int> v(p, &a);
  return v.empty() ? 0 : v[0];
}

auto main() -> int
{
  return hole();
}
