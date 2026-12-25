// Callers of a virtual function only see what the base says.
#include <auxid/validator.hpp>
#include <cstddef>
#include <cstring>

AU_PROFILE(strict);

class Base
{
  public:
  Base() = default;
  Base(const Base &) = delete;
  auto operator=(const Base &) -> Base & = delete;
  virtual ~Base() = default;

  virtual auto at(std::size_t) const -> int
  {
    return 0;
  }

  virtual auto length(const char *) const -> std::size_t
  {
    return 0;
  }

  AU_NULL_TERMINATED virtual auto name() const -> const char *AU_IN(static)
  {
    return "base";
  }

  virtual auto pick(const int &AU_IN(a) x, const int &y) const -> const int &AU_IN(a)
  {
    return y > 0 ? x : x; // expect: likely-bug
  }

  AU_NEEDS_TRUSTED("i is below 4") virtual auto risky(std::size_t) const -> int
  {
    return 0;
  }
};

class Derived final : public Base
{
  public:
  AU_TRUSTED("the caller keeps i below 4")

  AU_NEEDS_TRUSTED("i is below 4") auto at(std::size_t i) const -> int override // expect: annotation-mismatch
  {
    return m_x[i];
  }

  AU_TRUSTED("s ends in a null")

  auto length(AU_NULL_TERMINATED const char *s) const -> std::size_t override // expect: annotation-mismatch
  {
    return std::strlen(s);
  }

  AU_TRUSTED("wrong on purpose") auto name() const -> const char *AU_IN(static) override // expect: annotation-mismatch
  {
    static constexpr char raw[] = {'a', 'b'};
    return raw;
  }

  AU_TRUSTED("wrong on purpose")

  auto pick(const int &x, const int &AU_IN(a) y) const -> const int &AU_IN(a) override // expect: annotation-mismatch
  {
    return x > 0 ? y : y; // expect: likely-bug
  }

  AU_TRUSTED("the caller keeps i below 4")

  AU_NEEDS_TRUSTED("i is below 4") auto risky(std::size_t i) const -> int override
  {
    return m_x[i];
  }

  private:
  int m_x[4] = {1, 2, 3, 4};
};
