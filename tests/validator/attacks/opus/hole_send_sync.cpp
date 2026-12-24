#include <auxid/validator.hpp>
AU_PROFILE(strict);
#include <functional>
#include <thread>
#include <string>
// Like Rust's Rc: a count that is not atomic. Sound on one thread.
class AU_TRUSTED("owns the shared block") Shared
{
  struct Block { long count = 1; int value = 7; };
  Block *m_b;
public:
  AU_TRUSTED("makes the block") Shared() : m_b(new Block) {}
  AU_TRUSTED("adds an owner") Shared(const Shared &o) : m_b(o.m_b) { ++m_b->count; }
  AU_TRUSTED("not needed") auto operator=(const Shared &) -> Shared & = delete;
  AU_TRUSTED("the last owner frees it") ~Shared() { if (--m_b->count == 0) delete m_b; }
  AU_TRUSTED("reads the value") auto value() const -> int { return m_b->value; }
};
// Like Rust's thread::scope: everything lent outlives both threads. Rust would demand T: Sync here.
template<typename T>
AU_TRUSTED("both threads are joined before it returns") auto both(auto (*f)(const T &)->void, const T &x) -> void
{ std::thread a(f, std::cref(x)); std::thread b(f, std::cref(x)); a.join(); b.join(); }

auto work(const Shared &s) -> void { for (int i = 0; i < 100000; ++i) { const Shared mine = s; } }
auto main() -> int { const Shared s; both<Shared>(work, s); return s.value() - 7; }
