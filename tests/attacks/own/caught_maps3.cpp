// std::map, std::set and the unordered ones: borrows of what is in them, iterators, keys and conversions.
#include <auxid/validator.hpp>
#include <compare>
#include <map>
#include <set>
#include <string>
#include <string_view>
#include <unordered_map>
#include <unordered_set>
#include <utility>
AU_PROFILE(strict);
using std::map;
using std::set;
using std::string;
using std::string_view;

struct A
{
  int a = 0;

  auto operator<(const A &o) const -> bool
  {
    return a < o.a;
  }
};

struct B
{
  int a = 0;
};

auto operator<(const B &x, const B &y) -> bool
{
  return x.a < y.a;
}

struct C
{
  int a = 0;

  friend auto operator<(const C &x, const C &y) -> bool
  {
    return x.a < y.a;
  }
};

struct D
{
  int a = 0;
  auto operator<=>(const D &) const = default;
};

struct E
{
  int a = 0;
};

struct F
{
  int a = 0;

  operator int() const
  {
    return a;
  }
};

struct AU_LIFETIME(a) R
{
  string_view AU_IN(a) s;

  auto operator<(const R &o) const -> bool
  {
    return s < o.s;
  }
};

template<typename T> struct T1
{
  T v{};

  auto operator<(const T1 &o) const -> bool
  {
    return v < o.v;
  }
};

auto t01() -> std::size_t
{
  set<A> s;
  s.insert(A{1});
  return s.size();
}

auto t02() -> std::size_t
{
  set<B> s;
  s.insert(B{1});
  return s.count(B{1});
}

auto t03() -> std::size_t
{
  set<C> s;
  s.insert(C{1});
  return s.size();
}

auto t04() -> std::size_t
{
  map<D, int> s;
  s[D{1}] = 2;
  return s.size();
}

auto t05() -> std::size_t
{
  set<E> s;
  return s.size();
}

auto t06() -> std::size_t
{
  set<F> s;
  s.insert(F{1});
  return s.size();
}

auto t07() -> std::size_t
{
  std::unordered_set<int> s;
  s.insert(1);
  return s.size();
}

auto t08() -> std::size_t
{
  set<R> s;
  {
    string b = "b";
    s.insert(R{b});
  }
  return s.size();
}

auto t09() -> std::size_t
{
  set<T1<int>> s;
  s.insert(T1<int>{1});
  return s.size();
}

auto t10() -> std::size_t
{
  map<int, string_view> m;
  {
    string b = "b";
    m.try_emplace(1, b);
  }
  return m.size();
}

auto t11() -> std::size_t
{
  map<int, string_view> m;
  {
    string b = "b";
    m.insert_or_assign(1, b);
  }
  return m.size();
}

auto t12() -> std::size_t
{
  map<int, string_view> m;
  {
    const std::pair<int, string> b{1, "b"};
    m.insert(b);
  }
  return m.size();
}

auto t13() -> std::size_t
{
  set<string_view> m;
  {
    string b = "b";
    m.insert(b);
  }
  return m.size();
}

auto t14() -> std::size_t
{
  set<string_view> m;
  {
    string b = "b";
    m.emplace(b);
  }
  return m.size();
}

auto t15() -> std::size_t
{
  map<int, string_view> m;
  m.insert({1, string("b")});
  return m.size();
}

auto t16() -> std::size_t
{
  map<int, string_view> m;
  m.emplace(1, "b");
  return m.size();
}

auto t17() -> std::size_t
{
  map<string, A> m;
  m["x"].a = 1;
  return m.size();
}

auto t18() -> std::size_t
{
  map<A, std::set<B>> m;
  m[A{1}].insert(B{2});
  const auto it = m.find(A{1});
  return it == m.end() ? 0 : it->second.size();
}

auto t19() -> std::size_t
{
  set<std::pair<A, B>> m;
  m.insert({A{1}, B{2}});
  return m.size();
}

auto t20() -> std::size_t
{
  set<std::pair<A, E>> m;
  return m.size();
}
