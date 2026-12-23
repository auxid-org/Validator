// Hole 20: Flowing off the end of a non-void function without returning is accepted
// (UB [stmt.return]/2, UBSan return-type / garbage object / crash).
// At src/borrow.cpp:3615-3617 and 2771-2786, Checker::run() calls leave(nullptr, ...)
// when the end of the function body is reachable, and leave() never checks that the
// return type is void.
#include <auxid/validator.hpp>
#include <memory>

AU_PROFILE(strict);

auto hole() -> std::unique_ptr<int>
{
}

auto main() -> int
{
  auto p = hole();
  return p ? *p : 0;
}
