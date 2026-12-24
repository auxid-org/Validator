// Holes that moving an element leaves in a container, and what removes them again.
#include <auxid/validator.hpp>
#include <array>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>
AU_PROFILE(strict);
using S = std::string;
using VS = std::vector<S>;

struct Item
{
  S name;
  int n = 0;
};

auto take(S s) -> int
{
  return s.empty() ? 0 : 1;
}

auto t01(VS &v) -> S
{
  S s = std::move(v.back());
  return s;
}

auto t02(VS &v) -> S
{
  S s = std::move(v[0]);
  v.pop_back();
  return s;
}

auto t03(VS &v) -> S
{
  S s = std::move(v.front());
  v.pop_back();
  return s;
}

auto t04(VS &v, bool b) -> S
{
  S s = std::move(v.back());
  if (b)
    v.pop_back();
  return s;
}

auto t05(VS &v, bool b) -> S
{
  S s = b ? std::move(v.back()) : S("x");
  return s;
}

auto t06(VS &v, bool b) -> S
{
  S s;
  if (b)
    s = std::move(v.back());
  else
    s = std::move(v[0]);
  v.pop_back();
  return s;
}

auto t07(VS &v) -> int
{
  S s = std::move(v.back());
  v.push_back("x");
  v.pop_back();
  return take(s);
}

auto t08(VS &v) -> int
{
  const int n = take(std::move(v.back()));
  const int m = take(v.back());
  v.pop_back();
  return n + m;
}

auto t09(VS &v) -> void
{
  for (auto &s : v)
    take(std::move(s));
}

auto t10(VS &v) -> int
{
  int n = 0;
  for (auto &s : v)
  {
    n = take(std::move(s));
    n = take(s);
  }
  v.clear();
  return n;
}

auto t11(VS &v) -> int
{
  int n = 0;
  for (auto &s : v)
    n = take(std::move(s));
  for (auto &s : v)
    n = take(s);
  v.clear();
  return n;
}

auto t12(VS &v, bool b) -> int
{
  int n = 0;
  for (auto &s : v)
  {
    n = take(std::move(s));
    if (b)
      return n;
  }
  v.clear();
  return n;
}

auto t13(VS &v) -> int
{
  auto &r = v[0];
  const int n = take(std::move(r));
  const int m = take(v[0]);
  v.clear();
  return n + m;
}

auto t14(std::span<S> v) -> int
{
  return take(std::move(v[0]));
}

auto t15(std::span<S> v) -> void
{
  for (auto &s : v)
    take(std::move(s));
}

auto t16(const VS &v) -> int
{
  return take(std::move(v[0]));
}

auto t17() -> int
{
  VS v = {"a"};
  std::span<S> s = v;
  for (auto &x : s)
    take(std::move(x));
  return take(v[0]);
}

auto t18(std::optional<S> &o) -> int
{
  if (!o)
    return 0;
  const int n = take(std::move(*o));
  return n + take(*o);
}

auto t19(VS &v) -> std::size_t
{
  const std::string_view w = v.back();
  const S s = std::move(v.back());
  v.pop_back();
  return w.size() + s.size();
}

auto t20(VS &v) -> std::size_t
{
  S &r = v.back();
  v.pop_back();
  return r.size();
}

auto t21(VS &v) -> int
{
  const auto f = [&] { return take(std::move(v.back())); };
  const int n = f();
  v.pop_back();
  return n;
}

struct Bag
{
  VS m_v;

  auto t22() -> S
  {
    return std::move(m_v.back());
  }

  auto t23() -> S
  {
    S s = std::move(m_v.back());
    m_v.pop_back();
    return s;
  }

  auto size() const -> std::size_t
  {
    return m_v.size();
  }

  auto t24() -> std::size_t
  {
    S s = std::move(m_v.back());
    const auto n = size();
    m_v.pop_back();
    return n;
  }
};

auto t25(std::vector<Item> &v) -> S
{
  S s = std::move(v.back().name);
  v.pop_back();
  return s;
}

auto t26(std::vector<VS> &v) -> S
{
  S s = std::move(v.back()[0]);
  v.pop_back();
  return s;
}

auto t27(std::vector<VS> &v) -> S
{
  S s = std::move(v[0].back());
  v.pop_back();
  return s;
}

auto t28(VS &v, VS &w) -> int
{
  S &r = v.size() > 1 ? v[0] : w[0];
  const int n = take(std::move(r));
  v.clear();
  return n;
}

auto t29(VS &v, VS &w) -> int
{
  S &r = v.size() > 1 ? v[0] : w[0];
  const int n = take(std::move(r));
  {
  }
  v.clear();
  w.clear();
  return n;
}

auto t30(S &a, VS &v) -> int
{
  S &r = v.empty() ? a : v[0];
  const int n = take(std::move(r));
  v.clear();
  return n;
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

auto t32(VS &v) -> int
{
  int n = 0;
  while (!v.empty())
  {
    n = take(std::move(v.back()));
  }
  return n;
}

auto t33(std::vector<std::unique_ptr<int>> &v) -> int
{
  const auto p = std::move(v.back());
  auto &q = v.back();
  v.pop_back();
  return p ? *p : 0;
}

auto t34(std::unique_ptr<S> p) -> S
{
  if (!p)
    return "x";
  S s = std::move(*p);
  p.reset();
  return s;
}

auto t35(std::unique_ptr<S> &p) -> S
{
  if (!p)
    return "x";
  return std::move(*p);
}

auto t36(std::unique_ptr<S> &p) -> S
{
  if (!p)
    return "x";
  S s = std::move(*p);
  *p = "new";
  return s;
}

auto t37(std::array<S, 2> &a) -> S
{
  return std::move(a[0]);
}

auto t38(VS &v) -> int
{
  const VS w = std::move(v);
  v.pop_back();
  return take(w[0]);
}

auto t39(VS &v) -> int
{
  const int n = static_cast<int>(VS(std::move(v)).size() % 9);
  v.clear();
  return n;
}

auto t40(VS &v, S &out) -> void
{
  S &r = v[0];
  out = std::move(r);
  r = "x";
}

auto t41(VS &v) -> int
{
  auto &r = v[0];
  auto &q = r;
  const int n = take(std::move(q));
  return n + take(r);
}

auto t42(std::vector<std::string_view> &v) -> std::size_t
{
  auto s = std::move(v.back());
  v.pop_back();
  return s.size();
}

auto t43() -> std::size_t
{
  std::vector<std::string_view> v;
  {
    S s = "abc";
    v.push_back(s);
  }
  auto w = std::move(v.back());
  return w.size();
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

auto t46(VS &v) -> int
{
  int n = 0;
  for (auto it = v.begin(); it != v.end(); ++it)
    n = take(std::move(*it));
  v.clear();
  return n;
}

auto t47(VS &v) -> int
{
  auto it = v.begin();
  if (it == v.end())
    return 0;
  const int n = take(std::move(*it));
  return n + take(*it);
}

auto t48(std::pair<S, int> &p) -> S
{
  return std::move(std::get<0>(p));
}

auto t49(VS &v) -> int
{
  auto &r = v.back();
  const int n = take(std::move(r));
  v.pop_back();
  return n;
}

auto t50(VS &v) -> S
{
  S s = std::move(v.back());
  AU_TRUSTED("x")
  {
    v.pop_back();
  }
  return s;
}

struct Deep
{
  VS a;
  VS b;
  std::vector<Item> c;
};

auto t51(Deep &d) -> S
{
  S s = std::move(d.a.back());
  d.b.pop_back();
  return s;
}

auto t52(Deep &d) -> S
{
  S s = std::move(d.a.back());
  d.a.pop_back();
  return s;
}

auto t53(std::vector<Deep> &d) -> S
{
  S s = std::move(d.back().a.back());
  d.back().a.pop_back();
  return s;
}

auto t54(std::vector<Deep> &d) -> S
{
  S s = std::move(d.back().a.back());
  d.back().b.pop_back();
  return s;
}

auto t55(Deep &d) -> S
{
  S s = std::move(d.a.back());
  d.b.clear();
  return s;
}

auto t56(VS &v) -> S
{
  S s = std::move(v.back());
  S t = std::move(v.back());
  v.pop_back();
  return s;
}

auto t57(VS &v) -> int
{
  int n = 0;
  for (int i = 0; i < 2; ++i)
  {
    n = take(std::move(v.back()));
    if (i == 1)
      v.pop_back();
  }
  return n;
}

auto t58(std::vector<Item> &v) -> void
{
  for (auto &i : v)
  {
    auto &n = i.name;
    take(std::move(n));
  }
}

auto t59(std::vector<Item> &v) -> void
{
  for (auto &i : v)
  {
    auto &n = i.name;
    take(std::move(n));
  }
  v.clear();
}

auto t60(std::vector<Item> &v) -> void
{
  for (auto &[name, n] : v)
    take(std::move(name));
}
