// Hole 13: std::make_unique for modelled stdlib types bypasses constructor safety checks
// (free of stack memory / null pointer dereference / OOB read).
// At src/borrow.cpp:2184-2216, eval_std for make_unique only evaluates and loads arguments
// without invoking eval_construct's checks (forbid_strings, unique_ptr raw-pointer check).
// Here make_unique<unique_ptr<int>>(&x) constructs an owning unique_ptr from a stack address.
#include <auxid/validator.hpp>
#include <memory>

AU_PROFILE(strict);

auto hole() -> void
{
  int x = 42;
  auto p = std::make_unique<std::unique_ptr<int>>(&x);
  (void)p;
}

auto main() -> int
{
  hole();
  return 0;
}
