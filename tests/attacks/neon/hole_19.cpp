// Hole 19: Deleting a derived class through std::unique_ptr<Base> when Base has a
// non-virtual destructor is accepted (UB [expr.delete]/3, ASan bad-free / invalid pointer).
// At src/borrow.cpp:1882-1896, eval_construct() for std::unique_ptr does not check that
// Base has a virtual destructor when converting from std::unique_ptr<Derived>.
// With multiple inheritance, Base2* is offset from Derived*, so delete passes an interior
// pointer to free() (and with single inheritance, ~Derived() is skipped / sized delete mismatches).
#include <auxid/validator.hpp>
#include <memory>

AU_PROFILE(strict);

struct Base1
{
  int x = 1;
};

struct Base2
{
  int y = 2;
};

struct Derived : Base1, Base2
{
};

auto hole() -> void
{
  std::unique_ptr<Base2> p = std::make_unique<Derived>();
  (void)p;
}

auto main() -> int
{
  hole();
  return 0;
}
