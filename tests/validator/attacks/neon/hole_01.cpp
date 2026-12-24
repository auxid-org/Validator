// Hole 01: AU_IN(static) lifetime laundering (heap-use-after-free).
// Passing a local borrow to an AU_IN(static) parameter, initializing an AU_IN(static)
// field in an aggregate/constructor, or assigning a local borrow to an AU_IN(static)
// field is accepted with 0 errors because:
//   - Checker::within() (src/borrow.cpp:2764) skips all local loans (id >= 0),
//   - eval_init_list() (src/borrow.cpp:1817-1829) drops borrows when slots_of(T) is empty,
//   - assign()/store() (src/borrow.cpp:769, 902) drops borrows into AU_IN(static) fields.
// Result: a local std::string's view escapes as AU_IN(static) and triggers heap-use-after-free.
#include <auxid/validator.hpp>
#include <string>
#include <string_view>

AU_PROFILE(strict);

struct StaticHolder
{
  std::string_view AU_IN(static) v = "init";
  explicit StaticHolder(std::string_view AU_IN(static) sv) : v(sv)
  {
  }
};

auto launder() -> std::string_view AU_IN(static)
{
  std::string local = "temporary long string allocated on heap 1234567890";
  StaticHolder h(local);
  return h.v;
}

auto main() -> int
{
  std::string_view dangling = launder();
  return dangling[0] == 't' ? 0 : 1;
}
