// Derived classes made with {...}, and lambdas that capture structured bindings.
#include <auxid/validator.hpp>
#include <memory>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>
AU_PROFILE(strict);
using S = std::string;
using Sv = std::string_view;
using V = std::vector<int>;

struct Num
{
  int k = 0;
};

struct NumD : Num
{
  int j = 0;
};

struct AU_LIFETIME(a) T
{
  Sv AU_IN(a) t;
};

struct AU_LIFETIME(a) TD : T
{
  int n = 0;
};

struct AU_LIFETIME(a) AU_LIFETIME(b) TT : T
{
  Sv AU_IN(b) u;
};

struct AU_LIFETIME(a) M
{
  S &AU_IN(a) out;
};

struct AU_LIFETIME(a) MD : M
{
  int n = 0;
};

template<class X> struct H
{
  X v;
};

template<class X> struct HD : H<X>
{
  int n = 0;
};

struct AU_LIFETIME(a) TwoB : T, H<Sv AU_IN(a)>
{
};

struct Lit : H<Sv AU_IN(static)>
{
  int n = 0;
};

struct Uq : Num
{
  std::unique_ptr<int> p;
};

auto t01() -> int
{
  const NumD d{{1}, 2};
  return d.j;
}

auto t02() -> std::size_t
{
  S s = "a";
  const TD d{{s}, 1};
  s = "x";
  return d.t.size();
}

auto t03() -> std::size_t
{
  TD d{};
  {
    S s = "a";
    d = TD{{s}, 1};
  }
  return d.t.size();
}

auto t04() -> std::size_t
{
  S a = "a";
  S b = "b";
  const TT d{{a}, b};
  b = "x";
  return d.t.size();
}

auto t05() -> std::size_t
{
  S a = "a";
  S b = "b";
  const TT d{{a}, b};
  a = "x";
  return d.t.size();
}

auto t06() -> std::size_t
{
  S a = "a";
  S b = "b";
  const TT d{{a}, b};
  b = "x";
  return d.u.size();
}

auto t07() -> std::size_t
{
  S s = "a";
  MD x{{s}, 1};
  MD y{{s}, 1};
  x.out = "q";
  y.out = "r";
  return s.size();
}

auto t08() -> std::size_t
{
  S s = "a";
  MD x{{s}, 1};
  x.out = "q";
  return s.size();
}

auto t09() -> std::size_t
{
  S s = "a";
  const HD<Sv> d{{s}, 1};
  s = "x";
  return d.v.size();
}

auto t10() -> std::size_t
{
  S s = "a";
  const S o = "o";
  const TwoB d{{o}, {s}};
  s = "x";
  return d.v.size();
}

auto t11() -> std::size_t
{
  const S s = "a";
  const Lit d{{s}, 1};
  return d.v.size();
}

auto t12() -> std::size_t
{
  const Lit d{{"abc"}, 1};
  return d.v.size();
}

auto t13() -> std::size_t
{
  const TD d{T{S("long long long string on the heap")}, 1};
  return d.t.size();
}

auto t14(Sv AU_IN(q) s) -> TD AU_IN(q)
{
  return TD{{s}, 1};
}

auto t15() -> std::size_t
{
  S s = "a";
  const TD d = t14(s);
  s.clear();
  return d.t.size();
}

auto t16(std::unique_ptr<int> p) -> int
{
  const Uq u{{1}, std::move(p)};
  return p ? 1 : u.k;
}

auto t17() -> std::size_t
{
  S s = "a";
  const T t{s};
  const TD d{t, 1};
  s = "x";
  return d.t.size();
}

auto t18() -> std::size_t
{
  S s = "a";
  M m{s};
  const MD d{m, 1};
  m.out = "x";
  return d.out.size();
}

auto t20() -> int
{
  const NumD d{};
  return d.k;
}

auto t30() -> int
{
  auto [a, b] = std::pair<int, int>(1, 2);
  const auto f = [a, &b] {
    b = a;
    return 1;
  };
  f();
  return b;
}

auto t31() -> int
{
  auto [a, b] = std::pair<int, int>(1, 2);
  const auto f = [&b] { b = 3; };
  const int &x = b;
  f();
  return x + a;
}

auto t32() -> int
{
  auto [a, b] = std::pair<int, int>(1, 2);
  const auto f = [&b] { b = 3; };
  const int &x = a;
  f();
  return x;
}

auto t33() -> std::size_t
{
  std::pair<S, int> p("a", 1);
  auto &[a, b] = p;
  const auto f = [&a] { return a.size(); };
  p.first = "x";
  return f();
}

auto t34() -> std::size_t
{
  S s = "a";
  auto [a, b] = std::pair<Sv, int>(s, 1);
  const auto f = [a] { return a.size(); };
  s = "x";
  return f();
}

auto t35()
{
  auto [a, b] = std::pair<S, int>("a", 1);
  return [&a] { return a.size(); };
}

auto t36() -> std::size_t
{
  S s = "a";
  M m{s};
  const auto &[o] = m;
  const auto f = [&o] { o += "x"; };
  f();
  return s.size();
}

auto t37() -> std::size_t
{
  S s = "a";
  M m{s};
  auto &[o] = m;
  const auto f = [&o] { o += "x"; };
  const Sv v = o;
  f();
  return v.size();
}

auto t38() -> std::size_t
{
  S s = "a";
  M m{s};
  auto &[o] = m;
  const auto f = [&o] { o += "x"; };
  f();
  f();
  return s.size();
}

auto t39(V &v) -> int
{
  auto [a, b] = std::pair<std::span<int>, int>(v, 1);
  const auto f = [a] { a[0] = 1; };
  const int &x = v[0];
  f();
  return x;
}

auto t40() -> int
{
  auto [a, b] = std::pair<std::unique_ptr<int>, int>(nullptr, 1);
  const auto f = [&a] { return *a; };
  return f();
}

auto t41() -> int
{
  auto [a, b] = std::pair<std::unique_ptr<int>, int>(nullptr, 1);
  auto f = [&a] { a.reset(); };
  if (!a)
    return 0;
  const int &r = *a;
  f();
  return r;
}

auto t42() -> int
{
  auto [a, b] = std::pair<int, int>(1, 2);
  const auto f = [&] {
    const auto g = [&] { b = 3; };
    g();
  };
  const int &x = b;
  f();
  return x;
}

auto t43() -> int
{
  auto [a, b] = std::pair<int, int>(1, 2);
  const auto f = [&] {
    AU_TRUSTED("x")
    {
      b = 3;
    }
  };
  const int &x = b;
  f();
  return x;
}

auto t44() -> int
{
  auto [a, b] = std::pair<S, int>("a", 2);
  const auto f = [&a] {
    const Sv v = a;
    AU_TRUSTED("x")
    {
      a = "y";
    }
    return v.size();
  };
  return static_cast<int>(f() % 3);
}

auto t45() -> int
{
  auto [a, b] = std::pair<S, int>("a", 2);
  Sv k;
  const auto f = [&k](const S &x) { k = x; };
  {
    S z = "z";
    auto [c, d] = std::pair<S, int>("a", 2);
    f(c);
  }
  return k.empty();
}

auto t46() -> int
{
  auto [a, b] = std::pair<S, int>("a", 2);
  auto f = [a = std::move(a)] { return a.size(); };
  return static_cast<int>((f() + a.size()) % 3);
}

auto t47() -> int
{
  auto [a, b] = std::pair<S, int>("a", 2);
  auto f = [&a] {
    S q = std::move(a);
    return q.size();
  };
  return static_cast<int>((f() + a.size()) % 3);
}

auto t48() -> int
{
  int arr[2] = {1, 2};
  auto [a, b] = arr;
  const auto f = [a] { return a; };
  return f();
}

auto t49(const std::vector<std::pair<int, int>> &v) -> int
{
  int n = 0;
  for (const auto &[k, x] : v)
  {
    const auto f = [&k, &n, x] { n = k % 3 + x % 3; };
    f();
  }
  return n;
}

auto t50() -> int
{
  const auto [a, b] = std::pair<int, int>(1, 2);
  const auto f = [a, b] { return a % 3 + b % 3; };
  return f();
}

auto t51() -> int
{
  auto [a, b] = std::pair<int, int>(1, 2);
  const auto f = [&] { return [&a] { a = 2; }; };
  const auto g = f();
  const int &x = a;
  g();
  return x;
}

auto t52() -> int
{
  auto [a, b] = std::pair<int, int>(1, 2);
  const auto f = [&a](auto y) { a = y; };
  const int &x = a;
  f(2);
  return x;
}

auto t53() -> int
{
  auto [a, b] = std::pair<int, int>(1, 2);
  auto f = [a]() -> const int & { return a; };
  const int &x = f();
  {
    auto g = std::move(f);
  }
  return x;
}
