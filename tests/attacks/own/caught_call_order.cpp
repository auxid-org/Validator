// a.f(b) evaluates a before b. What b does to a is still seen.
#include <auxid/validator.hpp>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>
AU_PROFILE(strict);
using std::string;
using std::string_view;
using std::unique_ptr;
using std::vector;

struct S
{
  int n = 0;
  string s;

  auto add(int k) -> S &
  {
    n += k;
    return *this;
  }

  auto next() -> int
  {
    return ++n;
  }

  auto two(int a, int b) -> int
  {
    n = a;
    return b;
  }

  auto look(int k) const -> int
  {
    return n + k;
  }

  auto str() const -> const string &
  {
    return s;
  }
};

struct P
{
  S a;

  auto get() -> S &
  {
    return a;
  }

  auto next() -> int
  {
    return ++a.n;
  }

  auto wipe() -> int
  {
    a = S();
    return 0;
  }
};

auto grow(vector<S> &v) -> int
{
  v.push_back(S());
  return 1;
}

auto drop(unique_ptr<S> &p) -> int
{
  p.reset();
  return 1;
}

auto t01(P &p) -> void
{
  p.get().add(1);
  p.get().add(p.next());
}

auto t02(S &s) -> int
{
  return s.look(s.next());
}

auto t03(S &s) -> void
{
  s.add(s.next()).add(s.next());
}

auto t04(vector<S> &v) -> int
{
  return v[0].look(grow(v));
}

auto t05(unique_ptr<S> p) -> int
{
  if (!p)
    return 0;
  return p->look(drop(p));
}

auto t06(S &s) -> int
{
  return s.two(s.next(), s.next());
}

auto t07(S &s) -> int
{
  int i = 0;
  return s.two(i = 1, i);
}

auto t08(vector<int> &v) -> int
{
  int i = 0;
  return v[(i = 0)] + i;
}

auto t09(vector<vector<int>> &v) -> void
{
  v[0].push_back((v.clear(), 1));
}

auto t10(string &s) -> std::size_t
{
  return s.append("a").find((s.clear(), "b"));
}

auto t11(S &s) -> std::size_t
{
  return string_view(s.str()).find((s.s.clear(), 'b'));
}

auto t12(P &p) -> int
{
  return p.get().look(p.wipe());
}

auto t13() -> int
{
  int n = 0;
  const auto f = [&n](int k) { return n + k; };
  return f(1);
}

auto t14() -> int
{
  int n = 0;
  auto f = [&n](int k) {
    n += k;
    return n;
  };
  return f(f(1));
}

auto t15() -> int
{
  int n = 0;
  const auto f = [&n](int k) { return n + k; };
  return f(n = 2);
}

auto t16(std::map<int, S> &m) -> int
{
  return m[1].look((m.erase(1), 1));
}

auto t17(std::optional<S> &o) -> int
{
  if (!o)
    return 0;
  return o->look((o.reset(), 1));
}

auto t18(S s) -> int
{
  return s.look([t = std::move(s)] { return t.n; }());
}

auto t19(vector<unique_ptr<S>> &v) -> int
{
  const auto &p = v[0];
  if (!p)
    return 0;
  return p->look((v.clear(), 1));
}

auto t20(int a) -> int
{
  return (a = 1) + a;
}

auto t21(vector<int> &v) -> int
{
  return v[v.size() - 1];
}

auto t22(vector<vector<int>> &v) -> int
{
  return v[0][(v.clear(), 0)];
}

auto t23(S &s, int &k) -> bool
{
  return s.s == (s.s = "x");
}

auto t24(vector<string> &v) -> void
{
  v.push_back(v[0].append((v.clear(), "a")));
}

auto t25(vector<vector<int>> &v) -> void
{
  v[0][0] = (v.clear(), 1);
}

auto t26(vector<S> &v) -> void
{
  v[0].add(grow(v));
}

auto t27(std::map<int, vector<int>> &m) -> void
{
  m.at(1).push_back((m.clear(), 1));
}

auto t28(unique_ptr<vector<int>> p) -> void
{
  if (p)
    p->push_back((p.reset(), 1));
}

auto t29(std::optional<vector<int>> &p) -> void
{
  if (p)
    p->push_back((p.reset(), 1));
}

auto t30(vector<vector<int>> &v) -> void
{
  for (auto &x : v)
    x.push_back((v.clear(), 1));
}

auto t31(vector<vector<int>> &v) -> void
{
  auto it = v.begin();
  if (it != v.end())
    it->push_back((v.clear(), 1));
}

auto t32(vector<vector<int>> &v) -> void
{
  v[0].push_back(3);
  v[0].push_back(v[0][0]);
}
