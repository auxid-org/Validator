// Moving elements out of containers, so that no hole is left. Nothing may be reported.
#include <auxid/validator.hpp>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>
AU_PROFILE(strict);
using S = std::string;
using VS = std::vector<S>;

struct Item
{
  std::string name;
  int n = 0;
};

auto take(std::string s) -> int
{
  return s.empty() ? 0 : 1;
}

auto t01(std::vector<std::string> &v) -> std::string
{
  std::string s = std::move(v.back());
  v.pop_back();
  return s;
}

auto t04() -> int
{
  std::vector<std::string> v = {"a", "b"};
  int n = 0;
  for (auto &s : v)
    n = take(std::move(s));
  return n;
}

auto t05(std::optional<std::string> &o) -> std::string
{
  if (!o)
    return "x";
  std::string s = std::move(*o);
  o.reset();
  return s;
}

auto t06(std::vector<std::unique_ptr<int>> &v) -> std::unique_ptr<int>
{
  auto p = std::move(v.back());
  v.pop_back();
  return p;
}

auto t08(std::vector<Item> &v, std::vector<Item> &w) -> void
{
  for (auto &i : v)
    w.push_back(std::move(i));
  v.clear();
}

auto t10(std::vector<std::string> &v) -> std::string
{
  return std::exchange(v[0], "");
}

auto t25(std::vector<Item> &v) -> S
{
  S s = std::move(v.back().name);
  v.pop_back();
  return s;
}

auto t31(VS &v) -> int
{
  int n = 0;
  while (!v.empty())
  {
    n = take(std::move(v.back()));
    v.pop_back();
  }
  return n;
}

auto t34(std::unique_ptr<S> p) -> S
{
  if (!p)
    return "x";
  S s = std::move(*p);
  p.reset();
  return s;
}

auto t40(VS &v, S &out) -> void
{
  S &r = v[0];
  out = std::move(r);
  r = "x";
}

auto t42(std::vector<std::string_view> &v) -> std::size_t
{
  auto s = std::move(v.back());
  v.pop_back();
  return s.size();
}

auto t44(VS &v) -> void
{
  for (auto &s : v)
  {
    take(std::move(s));
    s = "again";
  }
}

auto t45(VS &v) -> int
{
  int n = 0;
  for (auto &s : v)
  {
    if (s.empty())
      continue;
    n = take(std::move(s));
  }
  v = VS{};
  return n;
}
