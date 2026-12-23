// Nothing here is wrong, although some of it looks like it, or cannot be evaluated.
#include <auxid/validator.hpp>

#include <cstdint>
#include <cstdlib>
#include <optional>
#include <string>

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

  // Fine for computers, and for auvld.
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
    AU_REQUIRES(x < 0 && x > 0);
    AU_ENSURES(r, r == 5);
    return x;
  }

  auto text(const std::string &s) -> std::size_t
  {
    AU_ENSURES(r, r == s.size());
    return s.size();
  }
} // namespace

AU_TRUSTED("the program") auto main(int argc, char **) -> int
{
  if (argc == 100)
    return stop(1) + forever(1) + never(1) + counted(1);
  return static_cast<int>(count_digits(5) + text("a")) + *next(1) + (ratio(1) ? 1 : 0) - 5;
}
