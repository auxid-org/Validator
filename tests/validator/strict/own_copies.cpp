// Classes that borrow and have copies of their own. What the other object borrows comes along.
#include <auxid/validator.hpp>

AU_PROFILE(strict);

struct Arena
{
  int used = 0;

  auto clear() -> void
  {
    used = 0;
  }
};

class AU_LIFETIME(a) Handle
{
  public:
  explicit Handle(const Arena &AU_IN(a) arena) : m_arena(&arena)
  {
  }

  Handle(const Handle &) = default;

  // Assigns by hand, as containers do.

  AU_TRUSTED("only copies the pointer") auto operator=(const Handle &other) -> Handle &
  {
    m_arena = other.m_arena;
    return *this;
  }

  ~Handle() = default;

  [[nodiscard]] auto used() const -> int
  {
    AU_TRUSTED("never null") return m_arena->used;
  }

  private:
  const Arena *AU_IN(a) m_arena;
};

auto kept() -> int
{
  const Arena arena;
  Handle h(arena);
  {
    const Arena inner;
    const Handle other(inner);
    h = other;
  }
  return h.used(); // expect: dangling-borrow
}

auto through_the_result() -> int
{
  Arena arena;
  Handle h(arena);
  const Arena second;
  const Handle other(second);
  const Handle &r = (h = other);
  arena.clear();
  return r.used(); // expect: invalidated-borrow
}

auto in_a_function(Handle &h, const Handle &other) -> void
{
  h = other;
} // expect: lifetime-mismatch

auto fine() -> int
{
  const Arena arena;
  const Arena second;
  Handle h(arena);
  const Handle other(second);
  h = other;
  return h.used();
}

// Two lifetimes, each for itself.
class AU_LIFETIME(a) AU_LIFETIME(b) Two
{
  public:
  Two(const Arena &AU_IN(a) first, const Arena &AU_IN(b) second) : m_first(&first), m_second(&second)
  {
  }

  Two(const Two &other) : m_first(other.m_first), m_second(other.m_second)
  {
  }

  auto operator=(const Two &other) -> Two &
  {
    m_first = other.m_first;
    m_second = other.m_second;
    return *this;
  }

  ~Two() = default;

  [[nodiscard]] auto first() const -> const Arena &AU_IN(a)
  {
    AU_TRUSTED("never null") return *m_first;
  }

  private:
  const Arena *AU_IN(a) m_first;
  const Arena *AU_IN(b) m_second;
};

auto two_lifetimes() -> int
{
  const Arena one;
  Arena two;
  Two t(one, two);
  const Two u(one, two);
  t = u;
  const Arena &first = t.first();
  two.clear();
  return first.used;
}

auto two_gone() -> int
{
  Arena one;
  const Arena two;
  Two t(two, two);
  const Two u(one, two);
  t = u;
  const Arena &first = t.first();
  one.clear();
  return first.used; // expect: invalidated-borrow
}

class AU_LIFETIME(a) AU_LIFETIME(b) Crossed
{
  public:
  Crossed(const Arena &AU_IN(a) first, const Arena &AU_IN(b) second) : m_first(&first), m_second(&second)
  {
  }

  Crossed(const Crossed &) = default;

  auto operator=(const Crossed &other) -> Crossed &
  {
    m_first = other.m_second;
    m_second = other.m_second;
    return *this; // expect: lifetime-mismatch
  }

  ~Crossed() = default;

  private:
  const Arena *AU_IN(a) m_first;
  const Arena *AU_IN(b) m_second;
};
