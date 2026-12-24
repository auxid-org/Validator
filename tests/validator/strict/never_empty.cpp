// A class can promise that a member is never empty. The validator proves it, and relies on it everywhere else.
#include <auxid/validator.hpp>
#include <memory>
#include <utility>

AU_PROFILE(strict);

struct Impl
{
  int value = 0;
};

class Text
{
  std::unique_ptr<Impl> m_impl;
  AU_INVARIANT(m_impl != nullptr);

  public:
  Text() : m_impl(std::make_unique<Impl>())
  {
  }

  Text(const Text &other) : m_impl(std::make_unique<Impl>(*other.m_impl))
  {
  }

  Text(Text &&) = default;

  auto operator=(Text &&other) -> Text &
  {
    m_impl = std::move(other.m_impl);
    return *this;
  }

  ~Text()
  {
    m_impl->value = 0; // expect: maybe-empty
  }

  auto value() const -> int
  {
    return m_impl->value;
  }

  auto clear() -> void
  {
    m_impl.reset(); // expect: maybe-empty
  }

  auto replace(std::unique_ptr<Impl> with) -> void
  {
    if (with)
      m_impl = std::move(with);
  }

  auto replace_unchecked(std::unique_ptr<Impl> with) -> void
  {
    m_impl = std::move(with); // expect: maybe-empty
  }
};

class Shared
{
  std::shared_ptr<Impl> m_impl = std::make_shared<Impl>();
  AU_INVARIANT(m_impl);

  public:
  auto value() const -> int
  {
    return m_impl->value;
  }
};

class Forgets
{
  std::unique_ptr<Impl> m_impl;
  AU_INVARIANT(m_impl != nullptr);

  public:
  Forgets() // expect: maybe-empty
  {
  }
};

class Default
{
  std::unique_ptr<Impl> m_impl; // expect: maybe-empty
  AU_INVARIANT(m_impl != nullptr);
};

auto moved() -> int
{
  Text a;
  const Text b = std::move(a);
  return a.value() + b.value(); // expect: use-after-move
}

// Functions that never return an empty one: every return gives something full.
auto make(int v) -> std::unique_ptr<Impl>
{
  if (v == 0)
    return std::make_unique<Impl>();
  return std::make_unique<Impl>(v);
}

auto make_two() -> std::unique_ptr<Impl>
{
  return make(2);
}

template<typename T> auto make_any() -> std::unique_ptr<T>
{
  AU_ENSURES(r, r != nullptr);
  AU_TRUSTED("new never gives null")
  return std::unique_ptr<T>(new T());
}

template<typename T> auto make_any_again() -> std::unique_ptr<T>
{
  return make_any<T>();
}

AU_TRUSTED("new never gives null") auto make_trusted() -> std::unique_ptr<Impl>
{
  AU_ENSURES(r, r != nullptr);
  return std::unique_ptr<Impl>(new Impl());
}

auto uses_makers() -> int
{
  auto a = make(1);
  auto b = make_two();
  auto c = make_any<Impl>();
  auto d = make_any_again<Impl>();
  auto e = make_trusted();
  return a->value + b->value + c->value + d->value + e->value;
}

// These may.
auto make_maybe(int v) -> std::unique_ptr<Impl>
{
  if (v == 0)
    return nullptr;
  return std::make_unique<Impl>(v);
}

AU_TRUSTED("says nothing about the result") auto make_silent() -> std::unique_ptr<Impl>
{
  return std::unique_ptr<Impl>(new Impl());
}

AU_TRUSTED("says something else") auto make_other(int v) -> std::unique_ptr<Impl>
{
  AU_ENSURES(r, v != 0);
  return std::unique_ptr<Impl>(new Impl());
}

// Strict code is not believed.
auto make_liar(int v) -> std::unique_ptr<Impl>
{
  AU_ENSURES(r, r != nullptr);
  return make_maybe(v);
}

auto make_forever() -> std::unique_ptr<Impl>
{
  return make_forever(); // expect: recursion
}

auto uses_others() -> int
{
  auto a = make_maybe(1);
  auto b = make_silent();
  auto c = make_other(1);
  auto d = make_liar(1);
  auto e = make_forever();
  int sum = a->value;  // expect: maybe-empty
  sum += b->value;     // expect: maybe-empty
  sum += c->value;     // expect: maybe-empty
  sum += d->value;     // expect: maybe-empty
  return sum + e->value; // expect: maybe-empty
}

class Maker
{
  public:
  virtual ~Maker() = default;
  virtual auto make() const -> std::unique_ptr<Impl>
  {
    return std::make_unique<Impl>();
  }
};

class EmptyMaker final : public Maker
{
  public:
  auto make() const -> std::unique_ptr<Impl> override
  {
    return nullptr;
  }
};

auto uses_override(const Maker &m) -> int
{
  auto p = m.make();
  return p->value; // expect: maybe-empty
}
