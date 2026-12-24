// std::map, std::set and the unordered ones: borrows of what is in them, iterators, keys and conversions.
#include <auxid/validator.hpp>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <unordered_map>
#include <utility>
#include <vector>
#include <span>
AU_PROFILE(strict);
using std::map;
using std::set;
using std::string;
using std::string_view;
using std::vector;
using M = map<string, int>;
using V = map<int, string>;
using W = map<int, string_view>;
using MV = map<int, vector<int>>;

struct H
{
  M m;
  MV v;

  auto find(const string &k) const -> int
  {
    const auto it = m.find(k);
    return it == m.end() ? 0 : it->second;
  }

  auto at(int k) const -> const vector<int> &
  {
    return v.at(k);
  }

  auto set(int k) -> void
  {
    v[k].push_back(1);
  }

  auto bad(int k) const -> void
  {
    auto &x = const_cast<MV &>(v)[k];
    x.clear();
  }
};

struct AU_LIFETIME(a) R
{
  map<int, string_view> AU_IN(a) m;

  auto put(string_view AU_IN(a) s) -> void
  {
    m[1] = s;
  }

  auto wrong(string_view s) -> void
  {
    m[1] = s;
  }
};

struct Tree
{
  map<string, Tree> kids;
  int n = 0;
};

struct Sh
{
  M m;
};

auto look(const M &m, const string &k) -> const int &
{
  return m.at(k);
}

auto take(int &a, int &b) -> void
{
  a = b;
}

auto grow(M &m, const int &v) -> int
{
  m["zz"] = 1;
  return v;
}

template<typename T> auto fill(T &t) -> void
{
  t[1] = "x";
}

auto t01() -> int
{
  H h;
  return h.find("a");
}

auto t02() -> std::size_t
{
  H h;
  h.set(1);
  const auto &v = h.at(1);
  h.set(2);
  return v.size();
}

auto t03(M &m) -> int
{
  return grow(m, m["a"]);
}

auto t04(M &m) -> void
{
  take(m["a"], m["b"]);
}

auto t05(V &m) -> void
{
  m.erase(m.begin()->first);
}

auto t06(M &m) -> void
{
  m[look(m, "a") > 0 ? "x" : "y"] = 1;
}

auto t07(set<string> &s) -> void
{
  for (const string &x : s)
  {
    s.erase(x);
    break;
  }
}

auto t08(set<string> &s) -> std::size_t
{
  const string *p = nullptr;
  for (const string &x : s)
    p = &x;
  s.clear();
  return p ? p->size() : 0;
}

auto t09() -> std::size_t
{
  R r;
  string s = "a";
  r.put(s);
  s = "b";
  return r.m.size();
}

auto t10() -> int
{
  Tree t;
  t.kids["a"].kids["b"].n = 1;
  const Tree &c = t.kids["a"];
  t.kids.clear();
  return c.n;
}

auto t11(Tree t) -> void
{
  t = t.kids["a"];
}

auto t12(Tree t) -> void
{
  t.kids = t.kids["a"].kids;
}

auto t13(Tree &t) -> void
{
  t.kids.insert({"x", t.kids["a"]});
}

auto t14(std::shared_ptr<Sh> p) -> void
{
  if (p)
    p->m["a"] = 1;
}

auto t15(std::shared_ptr<Sh> p) -> void
{
  if (p)
  {
    const auto it = p->m.find("a");
    if (it != p->m.end())
      it->second = 1;
  }
}

auto t16(const M &m) -> void
{
  auto it = m.begin();
  auto f = [it] { return 0; };
  f();
}

auto t17(M &m) -> int
{
  auto f = [&m] { m.clear(); };
  const int &r = m["a"];
  f();
  return r;
}

auto t18(M &m) -> int
{
  auto it = m.find("a");
  if (it == m.end())
    return 0;
  {
    M n;
    m = n;
  }
  return it->second;
}

auto t19(M &m) -> int
{
  auto it = m.find("a");
  if (it == m.end())
    it = m.begin();
  return it->second;
}

auto t20(M &m) -> int
{
  auto it = m.begin();
  while (it != m.end())
  {
    ++it;
    ++it;
  }
  return 0;
}

auto t21() -> std::size_t
{
  MV m;
  std::span<int> s = m[1];
  m[2].push_back(1);
  return s.size();
}

auto t22() -> std::size_t
{
  MV m;
  m[1].push_back(3);
  int n = 0;
  for (const int x : m[1])
    n += x;
  return m.size() + static_cast<std::size_t>(n);
}

auto t23() -> void
{
  int n = 0;
  auto l = [&n] { ++n; };
  map<int, decltype(l)> m;
  m.emplace(1, l);
  m.emplace(2, l);
}

auto t24() -> void
{
  V m;
  fill(m);
}

auto t25() -> std::size_t
{
  map<string_view, string_view> m;
  string a = "a";
  {
    string b = "b";
    m.insert_or_assign(a, b);
  }
  return m.begin()->second.size();
}

auto t26() -> std::size_t
{
  W m;
  {
    string b = "b";
    m.try_emplace(1, b);
  }
  for (auto it = m.begin(); it != m.end(); ++it)
    return it->second.size();
  return 0;
}

auto t27() -> int
{
  map<std::pair<int, string>, int> m;
  m[{1, "a"}] = 2;
  return m[{1, "a"}];
}

auto t28() -> void
{
  map<std::unique_ptr<int>, int> m;
  m.emplace(std::make_unique<int>(1), 2);
}

auto t29() -> int
{
  std::optional<M> o = M{};
  (*o)["a"] = 1;
  const int &r = (*o)["a"];
  o.reset();
  return r;
}

auto t30() -> string
{
  V m;
  m[1] = "a";
  string s = std::move(m[1]);
  return s + m[1];
}

auto t31() -> string
{
  V m;
  m[1] = "a";
  string s = std::move(m.at(1));
  return s;
}

auto t32(std::unordered_map<int, string> &m) -> void
{
  m.reserve(10);
  m.insert({1, "a"});
  for (auto &[k, v] : m)
    v += "x";
}

auto t33(M m) -> void
{
  auto &r = m["a"];
  m["a"] = 2;
  r = 3;
}

auto t34(M &a, M &b) -> void
{
  for (const auto &[k, v] : a)
    b[k] = v;
}

auto t35(M &a) -> void
{
  M &b = a;
  for (const auto &[k, v] : a)
    b[k] = v;
}

auto t36(map<string, M> &m) -> int
{
  int n = 0;
  for (auto &[k, x] : m)
    for (auto &[j, v] : x)
    {
      x.clear();
      n += v;
    }
  return n;
}

auto t37(std::multimap<int, string> &m) -> std::size_t
{
  const auto it = m.find(1);
  if (it == m.end())
    return 0;
  m.insert({1, "a"});
  return it->second.size();
}

auto t38() -> string_view
{
  static const M m = {{"a", 1}};
  for (const auto &[k, v] : m)
    return k;
  return "";
}

auto t39(V &m) -> void
{
  m.emplace(1, m.at(2));
}

auto t40(V &m) -> std::size_t
{
  const auto n = m.erase(1);
  return n;
}

auto t41(const map<const int *, int> &m) -> int
{
  for (const auto &[k, v] : m)
    return *k;
  return 0;
}

auto t42(M &m) -> int
{
  const auto [k, v] = *m.begin();
  return v;
}
