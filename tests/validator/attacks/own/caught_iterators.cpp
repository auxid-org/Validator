// Iterators that outlive a change, leave their container, or are mixed up. And uses that cannot be checked.
#include <auxid/validator.hpp>
#include <algorithm>
#include <array>
#include <functional>
#include <memory>
#include <numeric>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <tuple>
#include <utility>
#include <vector>
AU_PROFILE(strict);
using V = std::vector<int>;

struct User
{
  int n = 0;
  auto operator==(const User &) const -> bool = default;
};

auto t01(const V &v) -> int
{
  const auto it = v.begin();
  return *it;
}

auto t02(const V &v) -> int
{
  const auto it = v.end();
  return *it;
}

auto t03(const V &v) -> int
{
  return *v.begin();
}

auto t04(V &v) -> int
{
  auto it = v.begin();
  if (it == v.end())
    return 0;
  v.push_back(1);
  return *it;
}

auto t05(const V &v) -> int
{
  auto it = v.begin();
  if (it == v.end())
    return 0;
  ++it;
  return *it;
}

auto t06(const V &v, const V &w) -> int
{
  auto it = v.begin();
  if (it != w.end())
    return *it;
  return 0;
}

auto t07(const V &v) -> int
{
  auto it = v.begin();
  if (it != v.end())
    return 0;
  return *it;
}

auto t08(V &v) -> void
{
  for (auto it = v.begin(); it != v.end(); ++it)
    if (*it == 3)
      v.erase(it);
}

auto t09(V &v) -> void
{
  for (auto it = v.begin(); it != v.end(); ++it)
    if (*it == 3)
      it = v.erase(it);
}

auto t10(V &v) -> void
{
  for (auto it = v.begin(), end = v.end(); it != end;)
    if (*it == 3)
      it = v.erase(it);
    else
      ++it;
}

auto t11(V &v) -> int
{
  auto a = v.begin();
  if (a == v.end())
    return 0;
  auto b = a;
  a = v.erase(a);
  return *b;
}

auto t12(V &v) -> int
{
  auto a = v.begin();
  if (a == v.end())
    return 0;
  a = v.erase(a);
  return *a;
}

auto t13(V &v) -> int
{
  auto a = v.begin();
  if (a == v.end())
    return 0;
  const int &r = *a;
  a = v.erase(a);
  return r;
}

auto t14(V &v) -> int
{
  auto a = v.begin();
  if (a == v.end())
    return 0;
  const int &r = *a;
  *a = 3;
  return r;
}

auto t15(V &v, V &w) -> void
{
  std::sort(v.begin(), w.end());
}

auto t16(V &v) -> void
{
  std::sort(v.end(), v.begin());
}

auto t17(V &v) -> void
{
  v.erase(v.begin());
}

auto t18(V &v, V &w) -> void
{
  auto it = w.begin();
  if (it != w.end())
    v.erase(it);
}

auto t19(const V &v) -> int
{
  const auto it = v.begin() + 3;
  return it == v.end() ? 0 : *it;
}

auto t20(const V &v) -> int
{
  auto it = v.end();
  --it;
  return *it;
}

auto t21(const V &v) -> int
{
  auto it = v.begin();
  if (it != v.end())
    return it[5];
  return 0;
}

auto t22() -> int
{
  V::const_iterator it;
  {
    const V v = {1};
    it = v.begin();
  }
  return 0;
}

auto t23() -> int
{
  auto it = V{1, 2}.begin();
  return it - it > 0 ? 1 : 0;
}

auto t24(V &v) -> int
{
  int n = 0;
  for (auto it = v.begin(); it != v.end(); ++it)
  {
    v.clear();
    n = *it;
  }
  return n;
}

auto t25(V &v) -> int
{
  auto it = v.begin();
  if (it == v.end())
    return 0;
  V w = std::move(v);
  v = V{};
  return *it;
}

auto t26(V &v, V &w) -> int
{
  auto it = v.begin();
  if (it == v.end())
    return 0;
  std::swap(v, w);
  return *it;
}

auto t27(const V &v) -> V::const_iterator
{
  return v.begin();
}

auto t28(V::const_iterator it) -> int
{
  return 0;
}

struct Holds
{
  V::const_iterator it;
};

auto t30(const V &v) -> int
{
  const auto it = v.begin();
  if (it == v.end())
    return 0;
  const auto f = [it] { return *it; };
  return f();
}

auto t31(const V &v) -> int
{
  const auto it = v.begin();
  if (it == v.end())
    return 0;
  const auto f = [&] { return *it; };
  return f();
}

auto t32(const V &v) -> int
{
  const auto p = std::pair(v.begin(), v.end());
  return 0;
}

auto t33(const V &v) -> int
{
  const auto &it = v.begin();
  return 0;
}

auto t34(const V &v) -> V
{
  return V(v.end(), v.begin());
}

auto t35(V &v) -> void
{
  v.insert(v.begin(), 3);
}

auto t36(V &v, const V &w) -> void
{
  v.assign(w.end(), w.begin());
}

auto t37(V &v) -> void
{
  std::remove(v.begin(), v.end(), v[0]);
}

auto t38(V &v) -> bool
{
  return std::any_of(v.begin(), v.end(), [&v](int) {
    v.clear();
    return false;
  });
}

auto t39(V &v) -> bool
{
  return std::any_of(v.begin(), v.end(), [&v](int &x) {
    x = 1;
    return v.empty();
  });
}

auto t40(const std::vector<User> &v) -> bool
{
  return std::find(v.begin(), v.end(), User{}) != v.end();
}

auto t41(std::vector<double> &v) -> void
{
  std::sort(v.begin(), v.end());
}

auto t42(V &v) -> void
{
  std::sort(v.begin(), v.end(), [](int, int) { return true; });
}

auto t43(const V &v, const V &w) -> bool
{
  return std::equal(v.begin(), v.end(), w.begin());
}

auto t44(const V &v, V &w) -> void
{
  std::copy(v.begin(), v.end(), w.begin());
}

auto t45(const V &v, const V &w, bool b) -> int
{
  auto it = b ? v.begin() : w.begin();
  return it != v.end() ? *it : 0;
}

auto t46(const V &v) -> int
{
  int n = 0;
  for (auto it = v.begin(); it != v.end(); ++it)
  {
    ++it;
    n = *it;
  }
  return n;
}

auto t47(const V &v) -> int
{
  auto it = v.begin();
  while (it != v.end() || true)
  {
    return *it;
  }
  return 0;
}

auto t48(const V &v) -> int
{
  auto it = v.begin();
  const bool ok = it != v.end();
  return ok ? *it : 0;
}

auto t49(V &v) -> void
{
  v.erase(v.end(), v.begin());
}

auto t50(V &v) -> void
{
  auto it = v.begin();
  if (it != v.end())
  {
    v.erase(v.begin(), it);
  }
}

auto t51(std::string &s) -> char
{
  auto it = s.begin();
  if (it == s.end())
    return 'a';
  s += "more";
  return *it;
}

auto t52(std::vector<V> &v) -> int
{
  auto it = v.begin();
  if (it == v.end())
    return 0;
  const int &r = it->at(0);
  it->clear();
  return r;
}

auto t53(std::vector<V> &v) -> int
{
  auto it = v[0].begin();
  v.clear();
  return 0;
}

auto t54(std::string_view s) -> char
{
  const auto it = s.begin();
  return it != s.end() ? *it : 'a';
}

auto t55(const V &v) -> const int &
{
  const auto it = std::find(v.begin(), v.end(), 3);
  return *it;
}

auto t56() -> const int &
{
  const V v = {1};
  const auto it = v.begin();
  if (it != v.end())
    return *it;
  return *it;
}

auto t57(const V &v) -> int
{
  auto it = v.begin();
  if (it != v.end())
    AU_TRUSTED("moves it")
    {
      ++it;
    }
  return *it;
}

auto t58(V &v) -> int
{
  auto it = v.begin();
  if (it == v.end())
    return 0;
  auto &r = v;
  r.push_back(1);
  return *it;
}

auto t59(V &v) -> int
{
  auto it = v.begin();
  if (it == v.end())
    return 0;
  V &r = v;
  const int n = *it;
  r.push_back(1);
  return n;
}

auto t60(const V &v) -> int
{
  auto a = v.begin();
  auto b = v.begin();
  if (a != v.end())
  {
    b = a;
    ++a;
  }
  return *b;
}
#if !defined(_MSC_VER)
auto t61(const V &v) -> int
{
  return v.begin().base() ? 1 : 0;
}
#endif
auto t62(const V &v) -> int
{
  return *std::next(v.begin());
}

auto t63(const V &v) -> int
{
  return std::accumulate(v.begin(), v.end(), 0);
}

auto t64(V &v) -> bool
{
  return std::any_of(v.begin(), v.end(), [](auto &x) {
    const V w;
    return *w.begin() == x;
  });
}

auto t65(const std::vector<std::unique_ptr<int>> &v) -> int
{
  const auto it = v.begin();
  if (it == v.end())
    return 0;
  return **it;
}

auto t66(std::vector<std::string_view> &v) -> std::size_t
{
  auto it = v.begin();
  if (it == v.end())
    return 0;
  {
    const std::string s = "abc";
    *it = s;
  }
  return v.at(0).size();
}

auto t67() -> std::size_t
{
  std::vector<std::string_view> v;
  {
    const std::string s = "abc";
    v.push_back(s);
  }
  const auto it = v.begin();
  if (it == v.end())
    return 0;
  return it->size();
}

auto t68(V &v) -> int
{
  V w = {1};
  auto it = w.begin();
  if (it == w.end())
    return 0;
  w = v;
  return *it;
}

struct Bag
{
  auto grow() -> void
  {
    m_v.push_back(1);
  }

  auto t69() -> int
  {
    const auto it = m_v.begin();
    if (it == m_v.end())
      return 0;
    grow();
    return *it;
  }

  private:
  V m_v;
};

auto t70(V &v) -> int
{
  auto it = v.begin();
  const auto jt = it;
  if (it == v.end())
    return 0;
  return *jt;
}

auto t71(V &v, bool b) -> int
{
  auto it = v.begin();
  auto jt = it;
  if (it == v.end())
    return 0;
  if (b)
    jt = it;
  it = v.erase(it);
  return jt == v.end() ? 1 : 0;
}

auto t72(V &v) -> int
{
  auto it = v.begin();
  if (it == v.end())
    return 0;
  it = v.erase(it, v.end());
  return *it;
}

auto t73(const V &v) -> bool
{
  std::function<bool(int)> f;
  return std::any_of(v.begin(), v.end(), f);
}

auto t74(V &v) -> int
{
  auto it = std::min(v.begin(), v.end());
  return 0;
}

auto t75(std::vector<bool> &v) -> bool
{
  auto it = v.begin();
  return it != v.end() && *it;
}

auto t76(V &v) -> bool
{
  return v.erase(std::remove(v.begin(), v.end(), 3), v.end()) == v.end();
}

auto t77(const V &v, int n) -> int
{
  auto it = v.begin();
  if (it == v.end())
    return 0;
  switch (n)
  {
  case 1:
    ++it;
    break;
  default:
    break;
  }
  return *it;
}

auto t78(const V &v) -> int
{
  auto it = v.begin();
  if (it != v.end() && ((void) 0, true))
    return *it;
  return *it;
}

auto t79(const V &v) -> int
{
  for (auto it = v.begin();; ++it)
  {
    if (*it == 0)
      return 1;
  }
}

auto t80(const V &v) -> int
{
  auto it = v.begin();
  do
  {
    ++it;
  } while (it != v.end());
  return 0;
}

template<class C> auto t81(C &c) -> int
{
  auto it = c.begin();
  c.push_back(1);
  return it != c.end() ? *it : 0;
}

auto t81_use(V &v) -> int
{
  return t81(v);
}

auto t82(std::vector<std::string> &v) -> std::size_t
{
  std::string_view s;
  for (auto it = v.begin(); it != v.end(); ++it)
  {
    s = *it;
    it->clear();
  }
  return s.size();
}

auto t83(V &v) -> void
{
  for (const int x : v)
  {
    auto it = v.begin();
    if (it != v.end() && *it == x)
      v.erase(it);
  }
}

auto t84(V &v) -> int
{
  const auto it = v.begin();
  if (it == v.end())
    return 0;
  const auto f = [&] { v.push_back(1); };
  f();
  return *it;
}
