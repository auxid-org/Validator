// Hole 09: Checker::die() skips destructor borrow checks on moved-from objects
// (heap-use-after-free).
// At src/borrow.cpp:925, die() checks `!m_state.moved.count(place)` before calling alive().
// Unlike Rust, C++ still runs the destructor of a moved-from object at scope exit, and a
// defaulted move constructor copies string_view fields without clearing the source.
// Here `s` is destroyed before moved-from `r1`, so `~DtorReader()` reads freed memory.
#include <auxid/validator.hpp>
#include <string>
#include <string_view>
#include <utility>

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
  DtorReader r1;
  std::string s = "temporary long string allocated on heap 1234567890";
  r1.set(s);
  {
    DtorReader r2 = std::move(r1);
    (void)r2;
  }
}

auto main() -> int
{
  hole();
  return 0;
}
