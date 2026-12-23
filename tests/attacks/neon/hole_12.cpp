// Hole 12: std::unique_ptr<const T> constructor accepts raw pointers to stack/non-owned
// memory (free of stack memory / double free).
// At src/borrow.cpp:1882, eval_construct checks `holds_raw(args[0]->getType())`, but
// holds_raw() (src/borrow.cpp:220-232) returns false for `const T *`.
// Thus std::unique_ptr<const int>(&x) passes with 0 errors and calls delete on stack memory.
#include <auxid/validator.hpp>
#include <memory>

AU_PROFILE(strict);

auto hole() -> void
{
  int x = 42;
  std::unique_ptr<const int> p(&x);
  (void)p;
}

auto main() -> int
{
  hole();
  return 0;
}
