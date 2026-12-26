// Iterators of vectors and strings, used in every way that is known to be right. Nothing may be reported.
#include <auxid/validator.hpp>
#include <algorithm>
#include <memory>
#include <string>
#include <string_view>
#include <vector>
AU_PROFILE(strict);

struct Item
{
  std::string name;
  int n = 0;

  auto rename(std::string s) -> void
  {
    name = std::move(s);
  }
};

auto t01(const std::vector<int> &v) -> int
{
  int n = 0;
  for (auto it = v.begin(); it != v.end(); ++it)
    n = *it;
  return n;
}

auto t02(std::vector<int> &v) -> void
{
  for (auto it = v.begin(); it != v.end(); ++it)
    *it = 1;
}

auto t03(const std::vector<int> &v) -> bool
{
  return std::find(v.begin(), v.end(), 3) != v.end();
}

auto t04(std::vector<int> &v) -> void
{
  std::sort(v.begin(), v.end());
}

auto t05(const std::vector<int> &v) -> int
{
  const auto it = std::find(v.begin(), v.end(), 3);
  if (it == v.end())
    return 0;
  return *it;
}

auto t06(std::vector<int> &v) -> void
{
  for (auto it = v.begin(); it != v.end();)
  {
    if (*it == 3)
      it = v.erase(it);
    else
      ++it;
  }
}

auto t07(std::vector<int> &v) -> void
{
  v.erase(std::remove(v.begin(), v.end(), 3), v.end());
}

auto t08(const std::vector<int> &v, int limit) -> bool
{
  return std::any_of(v.begin(), v.end(), [&](int x) { return x > limit; });
}

auto t10(std::vector<Item> &v) -> int
{
  if (auto it = std::find_if(v.begin(), v.end(), [](const Item &i) { return i.n == 2; }); it != v.end())
  {
    it->rename("x");
    return it->n;
  }
  return 0;
}

auto t11(std::string &s) -> void
{
  for (auto it = s.begin(); it != s.end(); ++it)
    if (*it == 'a')
      *it = 'b';
}

auto t12(const std::vector<int> &v) -> std::ptrdiff_t
{
  const auto it = std::max_element(v.begin(), v.end());
  return it - v.begin();
}

auto t13(const std::vector<int> &v) -> int
{
  int n = 0;
  for (auto it = v.cbegin(), end = v.cend(); it != end; ++it)
    n = *it;
  return n;
}

struct Bag
{
  auto drop(int x) -> bool
  {
    const auto it = std::find(m_items.begin(), m_items.end(), x);
    if (it == m_items.end())
      return false;
    m_items.erase(it);
    return true;
  }

  auto sort() -> void
  {
    std::sort(m_items.begin(), m_items.end());
  }

  private:
  std::vector<int> m_items;
};

auto t15(std::vector<Item> &v) -> void
{
  v.erase(std::remove_if(v.begin(), v.end(), [](const auto &i) { return i.n == 0; }), v.end());
}

auto t16(std::vector<int> &v) -> int
{
  int n = 0;
  for (auto it = v.begin(); it != v.end(); ++it)
  {
    *it = 3;
    const int &r = *it;
    n = r;
  }
  return n;
}

auto t17(const std::vector<Item> &AU_IN(a) v) -> const std::string &AU_IN(a)
{
  const auto it = std::find_if(v.begin(), v.end(), [](const Item &i) { return i.n == 2; });
  if (it != v.end())
    return it->name;
  return v.at(0).name;
}

auto t18(std::vector<int> &v) -> void
{
  auto it = std::find(v.begin(), v.end(), 3);
  while (it != v.end())
  {
    it = v.erase(it);
    it = std::find(it, v.end(), 3);
  }
}

auto t19(const std::vector<int> &v) -> int
{
  auto it = v.begin();
  if (it != v.end() && *it > 3)
    return *it;
  return 0;
}

auto t20(const std::vector<int> &v) -> int
{
  int n = 0;
  for (int i = 0; i < 3; ++i)
    for (auto it = v.begin(); it != v.end(); ++it)
      n = *it;
  return n;
}

auto t21(std::vector<int> v) -> std::vector<int>
{
  std::sort(v.begin(), v.end());
  v.erase(std::unique(v.begin(), v.end()), v.end());
  return v;
}

auto t22(const std::vector<int> &v) -> int
{
  int n = 0;
  for (auto it = std::begin(v); it != std::end(v); ++it)
    n = *it;
  return n;
}

auto t23(const std::vector<std::vector<int>> &v) -> int
{
  int n = 0;
  for (auto it = v.begin(); it != v.end(); ++it)
    for (const int x : *it)
      n = x;
  return n;
}

auto t24(const std::vector<std::string> &v) -> std::ptrdiff_t
{
  return std::count(v.begin(), v.end(), "abc");
}
