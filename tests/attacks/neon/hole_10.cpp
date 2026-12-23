// Hole 10: drop_uses() returns false for C arrays of borrow-holding classes with
// non-trivial destructors (heap-use-after-free).
// At src/borrow.cpp:183-191, drop_uses() calls record_of(t) without unwrapping ArrayType,
// returning false for DtorReader[1]. Consequently die() never checks that arr's borrows
// are still alive when ~DtorReader() runs after `s` is destroyed.
#include <auxid/validator.hpp>
#include <string>
#include <string_view>

AU_PROFILE(strict);

class AU_LIFETIME(a) DtorReader
{
  std::string_view AU_IN(a) m_v = "static";
  char m_sink = 0;

public:
  auto set(std::string_view AU_IN(a) v) -> void
  {
    m_v = v;
  }
  ~DtorReader()
  {
    if (!m_v.empty())
      m_sink = m_v[0];
  }
};

auto hole() -> void
{
  DtorReader arr[1];
  std::string s = "temporary long string allocated on heap 1234567890";
  arr[0].set(s);
}

auto main() -> int
{
  hole();
  return 0;
}
