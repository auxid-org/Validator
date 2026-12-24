// std::map, std::set and the unordered ones: borrows of what is in them, iterators, keys and conversions.
#include <auxid/validator.hpp>
#include <algorithm>
#include <map>
#include <memory>
#include <set>
#include <string>
#include <string_view>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>
AU_PROFILE(strict);
using std::map;
using std::set;
using std::string;
using std::string_view;
using std::vector;
using M = map<string, int>;
using V = map<int, string>;
using W = map<int, string_view>;
using U = std::unordered_map<string, int>;

struct K
{
  int a = 0;

  auto operator<(const K &o) const -> bool
  {
    return a < o.a;
  }
};

struct Cmp
{
  auto operator()(int a, int b) const -> bool
  {
    return a > b;
  }
};

auto t01() -> int
{
  M m;
  m["a"] = 1;
  m["a"] += 2;
  return m.at("a");
}

auto t02(const M &m) -> int
{
  int n = 0;
  for (const auto &[k, v] : m)
    n += v;
  return n;
}

auto t03(M &m) -> void
{
  for (auto &[k, v] : m)
    v = 0;
}

auto t04(M &m) -> void
{
  for (const auto &[k, v] : m)
    m.erase(k);
}

auto t05(M &m) -> void
{
  for (const auto &e : m)
    m["x"] = e.second;
}

auto t06(const M &m) -> int
{
  const auto it = m.find("a");
  if (it == m.end())
    return 0;
  return it->second;
}

auto t07(const M &m) -> int
{
  const auto it = m.find("a");
  return it->second;
}

auto t08(M &m) -> int
{
  auto it = m.find("a");
  if (it == m.end())
    return 0;
  m.erase("a");
  return it->second;
}

auto t09(M &m) -> void
{
  auto it = m.find("a");
  if (it != m.end())
    it->second = 3;
}

auto t10(M &m) -> void
{
  for (auto it = m.begin(); it != m.end();)
    if (it->second == 0)
      it = m.erase(it);
    else
      ++it;
}

auto t11(M &m) -> void
{
  for (auto it = m.begin(); it != m.end(); ++it)
    if (it->second == 0)
      m.erase(it);
}

auto t12(V &m) -> std::size_t
{
  const string &s = m[1];
  m[2] = "x";
  return s.size();
}

auto t13(V &m) -> std::size_t
{
  const string &s = m.at(1);
  m.clear();
  return s.size();
}

auto t14(V &m) -> std::size_t
{
  const string &s = m.at(1);
  return s.size() + m.size();
}

auto t15() -> std::size_t
{
  W w;
  {
    string s = "a";
    w[1] = s;
  }
  return w.size();
}

auto t16() -> std::size_t
{
  W w;
  {
    string s = "a";
    w[1] = s;
  }
  return w[1].size();
}

auto t17() -> std::size_t
{
  W w;
  {
    string s = "a";
    w.insert({1, s});
  }
  return w.at(1).size();
}

auto t18() -> std::size_t
{
  W w;
  {
    string s = "a";
    w.emplace(1, string_view(s));
  }
  return w.at(1).size();
}

auto t19() -> std::size_t
{
  map<string_view, int> w;
  {
    string s = "a";
    w[s] = 1;
  }
  for (const auto &[k, v] : w)
    return k.size();
  return 0;
}

auto t20() -> bool
{
  map<string_view, int> w;
  {
    string s = "a";
    w[s] = 1;
  }
  return w.contains("x");
}

auto t21() -> bool
{
  M m;
  return m.insert({"a", 1}).second;
}

auto t22() -> void
{
  M m;
  m.insert({"a", 1});
  m.insert(std::make_pair(string("b"), 2));
  m.emplace("c", 3);
  m.try_emplace("d", 4);
  m.insert_or_assign("e", 5);
}

auto t23() -> int
{
  M m;
  return m.insert({"a", 1}).first->second;
}

auto t24() -> int
{
  M m;
  auto r = m.insert({"a", 1});
  m.clear();
  return r.first->second;
}

auto t25() -> int
{
  M m;
  const auto [it, ok] = m.insert({"a", 1});
  m.clear();
  return it->second;
}

auto t26(const char *p) -> void
{
  M m;
  m.emplace(p, 1);
}

auto t27() -> int
{
  map<K, int> m;
  return m[K{}];
}

auto t28() -> int
{
  map<int, int, Cmp> m;
  return m[1];
}

auto t29() -> int
{
  map<double, int> m;
  return m[1];
}

auto t30() -> int
{
  set<int> s{1, 2, 3};
  s.insert(4);
  s.erase(1);
  int n = 0;
  for (const int x : s)
    n += x;
  return n;
}

auto t31(set<int> &s) -> void
{
  for (const int x : s)
    s.insert(x + 1);
}

auto t32(const set<string> &s) -> bool
{
  return s.count("a") != 0 || s.contains("b");
}

auto t33(set<string> &s) -> std::size_t
{
  const auto it = s.lower_bound("a");
  if (it == s.end())
    return 0;
  const string &r = *it;
  s.erase(it);
  return r.size();
}

auto t34(const M &a, const M &b) -> int
{
  const auto it = a.find("x");
  if (it == b.end())
    return 0;
  return it->second;
}

auto t35(U &m) -> int
{
  m["a"] = 1;
  const auto it = m.find("a");
  if (it == m.end())
    return 0;
  return it->second;
}

auto t36(U &m) -> int
{
  int &r = m["a"];
  m["b"] = 1;
  return r;
}

auto t37(std::unordered_set<int> &s) -> void
{
  for (auto it = s.begin(); it != s.end();)
    if (*it == 0)
      it = s.erase(it);
    else
      ++it;
}

auto t38() -> void
{
  vector<int> v{1};
  const set<int> s(v.begin(), v.end());
}

auto t39(M &m) -> void
{
  auto it = m.begin();
  ++it;
}

auto t40(M &m) -> void
{
  auto it = m.end();
  --it;
}

auto t41(set<int> &s) -> int
{
  return *s.begin();
}

auto t42(const map<string, vector<int>> &m) -> int
{
  int n = 0;
  for (const auto &[k, v] : m)
    for (const int x : v)
      n += x;
  return n;
}

auto t43(map<string, vector<int>> &m) -> void
{
  m["a"].push_back(1);
  for (int &x : m["a"])
  {
    m["b"].push_back(x);
  }
}

auto t44() -> int
{
  map<int, std::unique_ptr<int>> m;
  m[1] = std::make_unique<int>(1);
  return *m[1];
}

auto t45() -> int
{
  map<int, std::unique_ptr<int>> m;
  m[1] = std::make_unique<int>(1);
  const auto &p = m[1];
  return p ? *p : 0;
}

auto t46(const M &m) -> void
{
  auto x = m;
  x["a"] = 1;
  M y = std::move(x);
  y.clear();
}

auto t47() -> std::size_t
{
  M m;
  M n = std::move(m);
  return m.size();
}

auto t48() -> const int &
{
  M m;
  m["a"] = 1;
  return m.at("a");
}

auto t49(const M &m) -> std::ptrdiff_t
{
  return std::distance(m.end(), m.begin());
}

auto t50(const M &m) -> bool
{
  return std::any_of(m.begin(), m.end(), [](const auto &e) { return e.second > 1; });
}

auto t51(M &m, M &n) -> void
{
  m.swap(n);
}

auto t52(V &m) -> void
{
  m[1] = m[2];
}

auto t53(M &m) -> void
{
  m.insert(m.begin(), m.end());
}

auto t54() -> bool
{
  map<string, int> a;
  const map<string, int> b;
  return a == b;
}

auto t55(M &m) -> void
{
  auto n = m.extract("a");
}

auto t56(M &m) -> void
{
  m = {};
  m = M{};
  m = {{"a", 1}};
}

auto t57() -> int
{
  std::multimap<int, int> m;
  m.insert({1, 2});
  m.emplace(1, 3);
  int n = 0;
  for (const auto &e : m)
    n += e.second;
  return n;
}

auto t58(std::multiset<int> &s) -> void
{
  const auto a = s.lower_bound(1);
  const auto b = s.upper_bound(0);
  s.erase(a, b);
}

auto t59(set<int> &s) -> void
{
  s.erase(s.find(1));
}

auto t60(set<int> &s) -> void
{
  const auto it = s.find(1);
  if (it != s.end())
    s.erase(it);
}
