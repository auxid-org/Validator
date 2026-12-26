// Algorithms of std::ranges over views, and over classes with a begin() and end() of their own.
#include <algorithm>
#include <auxid/validator.hpp>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

AU_PROFILE(strict);

class Text
{
  std::string m_s;

  public:
  explicit Text(std::string s) : m_s(std::move(s))
  {
  }

  auto add() -> void
  {
    m_s.push_back('x');
  }

  AU_TRUSTED("the first character of a string") auto begin() const -> const char *
  {
    return m_s.data();
  }

  AU_TRUSTED("the end of the same string") auto end() const -> const char *
  {
    return m_s.data() + m_s.size();
  }
};

class Wrong
{
  public:
  auto begin() const -> const char *;
  auto end() const -> const char *;
};

auto digits(std::string_view s) -> bool
{
  return std::ranges::all_of(s, [](char c) { return c >= '0' && c <= '9'; });
}

auto zeros(std::span<const int> s, int what) -> std::ptrdiff_t
{
  return std::ranges::count(s, what) + std::ranges::count_if(s, [what](int x) { return x == what; });
}

auto spaces(const Text &t) -> bool
{
  return std::ranges::any_of(t, [](char c) { return c == ' '; });
}

auto dead() -> bool
{
  std::string_view s;
  {
    std::string own("abc");
    s = own;
  }
  return std::ranges::any_of(s, [](char c) { return c == ' '; }); // expect: dangling-borrow
}

auto changes(Text &t) -> bool
{
  const auto blank = [&t](char c) {
    t.add();
    return c == ' ';
  };
  return std::ranges::any_of(t, blank); // expect: unknown-library expect: copied-lambda expect: invalidated-borrow
}

auto grows(std::string &t) -> bool
{
  const std::string_view v = t;
  const auto blank = [&t](char c) {
    t.push_back('x');
    return c == ' ';
  };
  return std::ranges::any_of(v, blank); // expect: unknown-library expect: copied-lambda
}

auto wrong(const Wrong &t) -> bool
{
  return std::ranges::any_of(t, [](char c) { return c == ' '; }); // expect: unknown-library
}

auto writes(std::span<int> s) -> bool
{
  const auto set = [](int &x) {
    x = 1;
    return x == 1;
  };
  return std::ranges::any_of(s, set); // expect: unknown-library
}

auto counts(std::string_view s) -> bool
{
  int n = 0;
  const auto blank = [&n](char c) {
    n = 1;
    return c == ' ';
  };
  return std::ranges::any_of(s, blank) && n == 1; // expect: unknown-library expect: copied-lambda
}
