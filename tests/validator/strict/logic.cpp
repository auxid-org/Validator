// Code that is safe, and does not do what was meant. All of these are warnings.
#include <auxid/validator.hpp>

#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

AU_PROFILE(strict);

// ---- What Clang's own checks find

auto same(int a) -> bool
{
  return a == a; // expect: likely-bug
}

auto twice(int a, int b) -> bool
{
  return a > 3 && b > 3 && a > 3; // expect: likely-bug
}

auto between(int a, int b, int c) -> bool
{
  return a < b < c; // expect: likely-bug
}

auto half(int a) -> double
{
  AU_REQUIRES(a < 100);
  return a / 2; // expect: likely-bug
}

auto count(const std::vector<int> &v) -> int
{
  int n = 0;
  for (std::uint8_t i = 0; i < v.size(); ++i) // expect: likely-bug
    n ^= v[i];
  return n;
}

auto area(int width, int height) -> int
{
  return width ^ (height & 1);
}

auto swapped(int width, int height) -> int
{
  return area(height, width); // expect: likely-bug
}

auto fifty() -> std::string
{
  return std::string('x', 50); // expect: likely-bug
}

auto fine(int width, int height, const std::vector<int> &v) -> bool
{
  int n = 0;
  for (std::size_t i = 0; i < v.size(); ++i)
    n ^= v[i];
  if (const int a = area(width, height); a != n)
    return a / 2 > 3 && n > 3;
  return std::string(50, 'x').size() < v.size();
}

// ---- A flag that nobody looks at in one case

// A line whose first word is wrong looks like an empty one.
auto lost(const std::vector<std::string> &lines) -> int
{
  int total = 0;
  for (const std::string &line : lines)
  {
    bool bad = false;
    int words = 0;
    for (const char c : line)
    {
      if (c == '/')
      {
        bad = true; // expect: lost-flag
        break;
      }
      ++words;
    }
    if (words == 0)
      continue;
    if (bad)
      return -1;
    total ^= words;
  }
  return total;
}

auto lost_at_the_end(std::string_view text) -> int
{
  bool failed = false;
  const bool is_short = text.size() < 3;
  if (!is_short)
    return 1;
  int n = 0;
  if (text.starts_with("-"))
    failed = true; // expect: lost-flag
  if (n == 0)
    return 0;
  return failed ? 1 : 2;
}

auto looked_at_first(const std::vector<std::string> &lines) -> int
{
  int total = 0;
  for (const std::string &line : lines)
  {
    bool bad = false;
    int words = 0;
    for (const char c : line)
    {
      if (c == '/')
      {
        bad = true;
        break;
      }
      ++words;
    }
    if (bad)
      return -1;
    if (words == 0)
      continue;
    total ^= words;
  }
  return total;
}

// The word was counted before it was looked at, so the line does not look empty.
auto counted_first(const std::vector<std::string> &lines) -> int
{
  int total = 0;
  for (const std::string &line : lines)
  {
    bool bad = false;
    bool any = false;
    for (const char c : line)
    {
      any = true;
      if (c == '/')
        bad = true;
    }
    if (!any)
      continue;
    if (bad)
      return -1;
    total ^= 1;
  }
  return total;
}

auto asked_together(std::string_view text) -> int
{
  bool bad = false;
  bool closed = false;
  for (const char c : text)
  {
    if (c == '"')
    {
      closed = true;
      break;
    }
    if (c == '/')
    {
      bad = true;
      break;
    }
  }
  if (!closed || bad)
    return -1;
  return 0;
}

// Another reason to leave can be more important, and nothing says that it was forgotten.
auto not_certain(const std::vector<int> &v, bool quiet) -> int
{
  bool found = false;
  for (const int x : v)
    if (x == 3)
      found = true;
  if (quiet)
    return 0;
  return found ? 1 : 2;
}

auto in_a_lambda(const std::vector<int> &v) -> int
{
  bool found = false;
  int n = 0;
  for (const int x : v)
    if (x == 3)
      found = true;
  const auto look = [&found]() -> bool { return found; };
  if (n == 0)
    return look() ? 1 : 0;
  return found ? 1 : 2;
}
