// Nothing here is wrong, although some of it looks like it, or cannot be evaluated.
#include <auxid/validator.hpp>

#include <cstdint>
#include <cstdlib>
#include <optional>
#include <string>
#include <vector>

AU_PROFILE(strict);

namespace
{
  int g_calls = 0;

  // The last one first.
  auto digits(std::uint64_t x) -> std::string
  {
    std::string s;
    do
    {
      s.push_back(static_cast<char>('0' + x % 10));
      x /= 10;
    } while (x != 0);
    return s;
  }

  auto count_digits(std::uint64_t x) -> std::size_t
  {
    AU_ENSURES(r, r >= 1 && r <= 20);
    return digits(x).size();
  }

  // Changes its parameter, and the condition means what it was.
  auto next(int x) -> std::optional<int>
  {
    AU_REQUIRES(x < 1'000'000);
    AU_ENSURES(r, r.has_value() == (x >= 0));
    AU_ENSURES(r, !r || *r == x + 1);
    if (x < 0)
      return std::nullopt;
    ++x;
    return x;
  }

  // Fine for computers, and for the validator.
  auto ratio(int a) -> bool
  {
    AU_ENSURES(r, r || !r);
    return 1.0 / static_cast<double>(a) > 0.5;
  }

  // Would end the program if this really ran.
  AU_TRUSTED("calls a C function") auto stop(int code) -> int
  {
    AU_ENSURES(r, r == code);
    std::exit(code);
  }

  AU_TRUSTED("changes a global") auto counted(int x) -> int
  {
    AU_ENSURES(r, r > 0);
    ++g_calls;
    return x == 0 ? 1 : g_calls;
  }

  auto forever(int x) -> int
  {
    AU_ENSURES(r, r == x);
    while (x != 1234567)
      x = x == 5 ? 6 : 5;
    return x;
  }

  auto never(int x) -> int
  {
    AU_REQUIRES(x < 0 && x / 2 > 0);
    AU_ENSURES(r, r == 5);
    return x;
  }

  auto text(const std::string &s) -> std::size_t
  {
    AU_ENSURES(r, r == s.size());
    return s.size();
  }

  // Only right because of what the constructor and the other functions do.
  class Even
  {
    std::vector<int> m_items;
    AU_INVARIANT(m_items.size() % 2 == 0);

public:
    explicit Even(int n)
    {
      AU_REQUIRES(n >= 0 && n < 10);
      m_items.resize(static_cast<std::size_t>(n) * 2);
    }

    ~Even() {}

    auto add(int item) -> void
    {
      m_items.push_back(item);
      half_done();
      m_items.push_back(item);
    }

    auto half_done() -> void {}

    auto get(std::size_t i) const -> int
    {
      AU_REQUIRES(i < m_items.size());
      AU_ENSURES(r, r == m_items[i ^ 1]);
      return m_items[i];
    }
  };

  // Its conditions stand in the body, which runs after the initializers.
  class Late
  {
    int m_twice;

public:
    explicit Late(int n) : m_twice(n * 2)
    {
      AU_REQUIRES(n > 0 && n < 100);
    }

    auto half() const -> int
    {
      AU_ENSURES(r, r > 0 && r < 100);
      return m_twice / 2;
    }
  };

  class Hidden
  {
    Hidden() = default;

public:
    static auto make() -> Hidden
    {
      return Hidden();
    }

    auto one() const -> int
    {
      AU_ENSURES(r, r == 1);
      return 1;
    }
  };
} // namespace

auto made() -> int
{
  Even e(1);
  e.add(2);
  return e.get(0) + Late(1).half();
}

AU_TRUSTED("the program") auto main(int argc, char **) -> int
{
  if (argc == 100)
    return stop(1) + forever(1) + never(1) + counted(1);
  return static_cast<int>(count_digits(5) + text("a")) + *next(1) + (ratio(1) ? 1 : 0) - 6 + Hidden::make().one() + made();
}
