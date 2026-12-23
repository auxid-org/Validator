// Hole 02: static_cast<T&&> bypasses eval_move (heap-use-after-free).
// Checker::eval_cast() (src/borrow.cpp:1409, 1425) treats static_cast<T&&> as a safe
// CK_NoOp and delegates to eval(sub) without marking the object moved or ending shared borrows.
// Move construction then only calls load() (EndedBy::Read), leaving shared borrows alive
// while the buffer is stolen and freed.
#include <auxid/validator.hpp>
#include <string>
#include <string_view>

AU_PROFILE(strict);

auto hole() -> char
{
  std::string s = "temporary long string allocated on heap 1234567890";
  std::string_view v = s;
  {
    std::string stolen = static_cast<std::string &&>(s);
    (void)stolen;
  }
  return v[0];
}

auto main() -> int
{
  return hole() == 't' ? 0 : 1;
}
