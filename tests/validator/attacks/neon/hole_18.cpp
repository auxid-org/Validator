// Hole 18: eval_init_list() zips r->fields() with InitListExpr::inits() without skipping
// unnamed bitfields (int : 0;), shifting fields and silently dropping borrows (heap-use-after-free).
// At src/borrow.cpp:1811-1831, Clang's r->fields() includes unnamed bitfields while
// InitListExpr::inits() omits them. Thus `local` is matched against `int : 0` (no slots),
// and the actual `std::string_view v` field is never processed.
#include <auxid/validator.hpp>
#include <string>
#include <string_view>

AU_PROFILE(strict);

struct AU_LIFETIME(a) BitfieldShift
{
  int : 0;
  std::string_view AU_IN(a) v;
};

auto hole() -> char
{
  std::string_view escaped = "static";
  {
    std::string local = "temporary long string allocated on heap 1234567890";
    BitfieldShift b{local};
    escaped = b.v;
  }
  return escaped[0];
}

auto main() -> int
{
  return hole() == 't' ? 0 : 1;
}
