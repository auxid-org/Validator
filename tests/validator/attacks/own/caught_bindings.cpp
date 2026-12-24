// Structured bindings, used in every way that goes wrong for ordinary variables.
#include <auxid/validator.hpp>
#include <memory>
#include <string>
#include <string_view>
#include <utility>
#include <vector>
AU_PROFILE(strict);

struct Box
{
  std::string s;
  int n = 0;
};

struct Deep
{
  std::pair<std::string, int> in;
  Box box;
};

struct AU_LIFETIME(a) AU_LIFETIME(b) Two
{
  std::string_view AU_IN(a) x;
  std::string_view AU_IN(b) y;
};

struct Priv
{
  std::string s;
  mutable int m = 0;
};

struct Bits
{
  unsigned a : 3;
  unsigned b : 5;
};

struct AU_LIFETIME(a) Ref
{
  const std::string &AU_IN(a) r;
  int n;
};

auto mk() -> Box
{
  return {"some long text that is on the heap", 1};
}

auto take(std::string s) -> int
{
  return s.empty() ? 0 : 1;
}

auto t02_nested() -> char
{
  std::string_view v;
  {
    auto [in, box] = Deep{{"abc", 1}, mk()};
    const auto &[p, q] = in;
    v = p;
  }
  return v.empty() ? 'a' : 'b';
}

auto t03_if_init() -> char
{
  std::string_view v;
  if (auto [s, n] = mk(); n == 1)
    v = s;
  return v.empty() ? 'a' : 'b';
}

auto t04_two(const std::string &AU_IN(a) k) -> std::string_view AU_IN(a)
{
  const std::string l = "x";
  const auto [x, y] = Two{k, l};
  return y;
}

auto t06_mutable() -> int
{
  const Priv p{"x", 1};
  const auto &[s, m] = p;
  m = 3;
  return m;
}

auto t08_ref() -> char
{
  std::string_view v;
  {
    const std::string t = "abc";
    const auto [r, n] = Ref{t, 1};
    v = r;
  }
  return v.empty() ? 'a' : 'b';
}

auto t10_moved_in_loop() -> int
{
  auto [s, n] = mk();
  for (int i = 0; i < 2; ++i)
    n = take(std::move(s));
  return n;
}

auto t11_loop_borrow(const std::vector<Box> &b) -> std::size_t
{
  std::string_view v;
  for (const auto [s, n] : b)
    v = s;
  return v.size();
}

auto t13_replace() -> std::size_t
{
  auto [s, n] = mk();
  const std::string_view v = s;
  s = "other";
  return v.size();
}

auto t14_ptr() -> int
{
  auto [p, n] = std::pair<std::unique_ptr<int>, int>(std::make_unique<int>(1), 2);
  const int &r = *p;
  p.reset();
  return r;
}

auto t15_pair_temp() -> std::size_t
{
  const auto &[v, n] = std::pair<std::string_view, int>(std::string("long text that is on the heap"), 1);
  return v.size();
}

auto t18_swap(std::pair<std::string, std::string> &p) -> std::size_t
{
  auto &[a, b] = p;
  const std::string_view v = a;
  std::swap(a, b);
  return v.size();
}

auto t19_lambda() -> int
{
  auto [s, n] = mk();
  const auto f = [&s = s] { return s.size(); };
  s.clear();
  return f() > 1 ? 1 : 0;
}

auto t20_const(const std::pair<int, int> &p) -> const int &
{
  const auto [a, b] = p;
  return a;
}

auto t21_whole_after_part() -> int
{
  Box b = mk();
  auto &[s, n] = b;
  const int k = take(std::move(s));
  return k + take(std::move(b.s));
}

auto t22_cond(std::vector<Box> &b) -> std::size_t
{
  auto &[s, n] = b[0];
  b.clear();
  return s.size();
}

template<class T> auto t23(T t) -> std::size_t
{
  auto [s, n] = std::move(t);
  const std::string_view v = s;
  s.clear();
  return v.size();
}

auto t23_use() -> std::size_t
{
  return t23(mk());
}
