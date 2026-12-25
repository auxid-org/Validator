// Whether anything says what a function should do, and whether that is enough. "goal:" marks what is reported.
#include <auxid/validator.hpp>

#include <span>
#include <string_view>
#include <vector>

AU_PROFILE(strict);

auto after(int x) -> int
{
  AU_REQUIRES(x < 1000);
  AU_ENSURES(r, r > x); // goal: [weak-goal] after(0) returns 1, and 2 would be right too, in 40 of 40 calls
  return x + 1;
}

auto twice(int x) -> int
{
  AU_REQUIRES(x < 1000 && x > -1000);
  AU_ENSURES(r, r == x + x);
  return x * 2;
}

// Two conditions are one goal.
auto larger(int a, int b) -> int
{
  AU_ENSURES(r, r >= a && r >= b);
  AU_ENSURES(r, r == a || r == b);
  return a > b ? a : b;
}

auto larger_somehow(int a, int b) -> int
{
  AU_ENSURES(r, r >= a && r >= b); // goal: [weak-goal] would be right too
  return a > b ? a : b;
}

auto percent(int x) -> int
{
  AU_ENSURES(r, r >= 0 && r <= 100); // goal: [weak-goal] percent(1) returns 1, and 0 would be right too
  return x < 0 ? 0 : x > 100 ? 100 : x;
}

// The examples say the rest.
auto percent_shown(int x) -> int
{
  AU_ENSURES(r, r >= 0 && r <= 100);
  AU_EXAMPLE(percent_shown(5) == 5);
  AU_EXAMPLE(percent_shown(-5) == 0 && percent_shown(500) == 100);
  return x < 0 ? 0 : x > 100 ? 100 : x;
}

auto is_even(int x) -> bool
{
  AU_ENSURES(r, r || x != 0); // goal: [weak-goal] and
  return x % 2 == 0;
}

auto positive(std::span<const int> all) -> std::vector<int>
{
  AU_ENSURES(r, r.size() <= all.size()); // goal: [weak-goal] an empty result would be right too
  std::vector<int> out;
  for (const int x : all)
    if (x > 0)
      out.push_back(x);
  return out;
}

auto wrong_example(int x) -> int
{
  AU_EXAMPLE(wrong_example(2) == 4); // goal: [runtime] AU_EXAMPLE failed: wrong_example(2) == 4, because wrong_example(2) is 5
  AU_EXAMPLE(wrong_example(1) == 2);
  AU_EXAMPLE(wrong_example(2147483647) == 0); // goal: [runtime] AU_EXAMPLE failed: wrong_example(2147483647) == 0, because
  return x + x + (x > 1 ? 1 : 0);
}

auto factorial(unsigned n) -> unsigned
{
  AU_REQUIRES(n < 13);
  AU_EXAMPLE(factorial(5) == 120);
  AU_EXAMPLE(factorial(13) == 0); // goal: [runtime] AU_REQUIRES failed: n < 13
  return n == 0 ? 1 : n * factorial(n - 1);
}

auto count_spaces(std::string_view text) -> int
{
  AU_EXAMPLE(count_spaces("a b c") == 2);
  AU_EXAMPLE(count_spaces("") == 1); // goal: [runtime] because count_spaces("") is 0
  int n = 0;
  for (const char c : text)
    n += c == ' ' ? 1 : 0;
  return n;
}

// Nothing says what these two do. Only the first one is marked, because there is one report for each file.
auto count(std::span<const int> all, int x) -> int // goal: [missing-goal] count (line 96), sign (line 104)
{
  int n = 0;
  for (const int y : all)
    n += y == x ? 1 : 0;
  return n;
}

auto sign(int x) -> int
{
  return x < 0 ? -1 : x > 0 ? 1 : 0;
}

// These need none: there is nothing to decide, or another condition is what they are for.
auto width(int x) -> int
{
  return x;
}

auto is_sum(int r, std::span<const int> all) -> bool
{
  long long sum = 0;
  for (const int x : all)
    sum += x;
  return r == sum;
}

auto sum(std::span<const int> all) -> int
{
  AU_REQUIRES(all.size() < 3 && (all.empty() || (all.front() < 9 && all.back() < 9 && all.front() > -9 && all.back() > -9)));
  AU_ENSURES(r, is_sum(r, all));
  int out = 0;
  for (const int x : all)
    out += x;
  return out;
}

class Counter
{
  int m_n = 0;

public:
  auto add(int by) -> int
  {
    AU_REQUIRES(by >= 0 && by < 100 && m_n < 1000);
    AU_ENSURES(r, r >= 0); // goal: [weak-goal] would be right too
    AU_ENSURES(r, r >= by);
    m_n += by;
    return m_n;
  }

  auto next() -> int
  {
    AU_REQUIRES(m_n < 1000);
    AU_ENSURES(r, r == m_n);
    m_n += 1;
    return m_n;
  }

  auto shown() const -> int
  {
    AU_EXAMPLE(Counter().shown() == 0);
    AU_EXAMPLE(Counter().shown() == 1); // goal: [runtime] because Counter().shown() is 0
    return m_n > 100 ? 100 : m_n;
  }
};
