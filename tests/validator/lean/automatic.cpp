// Functions whose AU_ENSURES are proven without a proof by hand. proofs.py also breaks some of them.
#include <auxid/validator.hpp>
#include <cstdint>
#include <optional>

AU_PROFILE(strict);

auto next(int x) -> int
{
  AU_PROVEN;
  AU_REQUIRES(x < 1000);
  AU_ENSURES(r, r > x && r == x + 1);
  return x + 1;
}

auto largest(int a, int b) -> int
{
  AU_PROVEN;
  AU_ENSURES(r, r >= a && r >= b);
  AU_ENSURES(r, r == a || r == b);
  return a > b ? a : b;
}

auto clamp(int x, int low, int high) -> int
{
  AU_PROVEN;
  AU_REQUIRES(low <= high);
  AU_ENSURES(r, r >= low && r <= high && (r == x || x < low || x > high));
  if (x < low)
    return low;
  if (x > high)
    return high;
  return x;
}

auto middle(uint32_t low, uint32_t high) -> uint32_t
{
  AU_PROVEN;
  AU_REQUIRES(low <= high);
  AU_ENSURES(r, r >= low && r <= high);
  return low + (high - low) / 2;
}

auto distance(int a, int b) -> int
{
  AU_PROVEN;
  AU_REQUIRES(a > -1000000 && a < 1000000 && b > -1000000 && b < 1000000);
  AU_ENSURES(r, r >= 0);
  AU_ENSURES(r, r == a - b || r == b - a);
  return a < b ? b - a : a - b;
}

auto twice(int32_t x) -> int64_t
{
  AU_PROVEN;
  AU_ENSURES(r, r == int64_t{2} * x);
  return static_cast<int64_t>(x) + x;
}

auto is_digit(char c) -> bool
{
  AU_PROVEN;
  AU_ENSURES(r, r == (c - '0' >= 0 && c - '0' <= 9));
  return c >= '0' && c <= '9';
}

auto pages(uint64_t bytes) -> uint64_t
{
  AU_PROVEN;
  AU_REQUIRES(bytes < 1000000000);
  AU_ENSURES(r, r * 4096 >= bytes && r * 4096 < bytes + 4096);
  return (bytes + 4095) / 4096;
}

auto is_power(uint32_t x) -> bool
{
  AU_PROVEN;
  AU_ENSURES(r, !r || (x & (x - 1)) == 0);
  return x != 0 && (x & (x - 1)) == 0;
}
enum class Color : uint8_t
{
  Red,
  Green,
  Blue
};

struct Range
{
  uint32_t from;
  uint32_t to;
};

auto add_capped(uint32_t a, uint32_t b) -> uint32_t
{
  AU_PROVEN;
  AU_ENSURES(r, r == (uint64_t{a} + b > 0xffffffffu ? 0xffffffffu : a + b));
  const uint32_t sum = a + b;
  return sum < a ? 0xffffffffu : sum;
}

auto size(int x) -> int
{
  AU_PROVEN;
  AU_REQUIRES(x != -2147483647 - 1);
  AU_ENSURES(r, r >= 0 && (r == x || r == -x));
  return x < 0 ? -x : x;
}

auto is_leap(uint32_t year) -> bool
{
  AU_PROVEN;
  AU_ENSURES(r, r == ((year % 4 == 0 && year % 100 != 0) || year % 400 == 0));
  if (year % 400 == 0)
    return true;
  if (year % 100 == 0)
    return false;
  return year % 4 == 0;
}

auto round_up(uint32_t x) -> uint32_t
{
  AU_PROVEN;
  AU_REQUIRES(x < 1000000);
  AU_ENSURES(r, r % 8 == 0 && r >= x && r - x < 8);
  return (x + 7) / 8 * 8;
}

auto after(Color c) -> Color
{
  AU_PROVEN;
  AU_ENSURES(r, r != c);
  switch (c)
  {
  case Color::Red:
    return Color::Green;
  case Color::Green:
    return Color::Blue;
  case Color::Blue:
    return Color::Red;
  }
  return Color::Red;
}

auto half(int x) -> std::optional<int>
{
  AU_PROVEN;
  AU_ENSURES(r, !r.has_value() || (*r > -1500000000 && *r < 1500000000 && *r * 2 == x));
  if (x % 2 != 0)
    return std::nullopt;
  return x / 2;
}

auto shorten(Range r0, uint32_t n) -> Range
{
  AU_PROVEN;
  AU_REQUIRES(r0.from <= r0.to);
  AU_ENSURES(r, r.from <= r.to && r.from == r0.from && r.to - r.from <= n);
  return r0.to - r0.from > n ? Range{r0.from, r0.from + n} : r0;
}

auto minutes(int hours, int rest) -> int
{
  AU_PROVEN;
  AU_REQUIRES(hours >= 0 && hours < 24 && rest >= 0 && rest < 60);
  AU_ENSURES(r, r >= 0 && r < 1440 && r / 60 == hours && r % 60 == rest);
  return hours * 60 + rest;
}

auto upper(char c) -> char
{
  AU_PROVEN;
  AU_ENSURES(r, r < 'a' || r > 'z');
  return c >= 'a' && c <= 'z' ? static_cast<char>(c - 32) : c;
}

auto rotate(uint32_t x) -> uint32_t
{
  AU_PROVEN;
  AU_ENSURES(r, ((r >> 7) | (r << 25)) == x);
  return (x << 7) | (x >> 25);
}

auto low_bits(uint32_t x) -> uint32_t
{
  AU_PROVEN;
  AU_ENSURES(r, r < 256);
  return x & 255;
}

auto bigger(int a, int b, int c) -> int
{
  AU_PROVEN;
  AU_ENSURES(r, r >= a && r >= b && r >= c && (r == a || r == b || r == c));
  int m = a;
  if (b > m)
    m = b;
  if (c > m)
    m = c;
  return m;
}
