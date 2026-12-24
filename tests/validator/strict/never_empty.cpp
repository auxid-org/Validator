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
