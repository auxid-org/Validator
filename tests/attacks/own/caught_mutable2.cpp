// The same in containers, behind other objects, and as results.
#include <auxid/validator.hpp>
#include <algorithm>
#include <memory>
#include <span>
#include <string_view>
#include <array>
#include <optional>
#include <string>
#include <utility>
#include <vector>
AU_PROFILE(strict);
using S = std::string;
using Sv = std::string_view;

struct AU_LIFETIME(a) W
{
  explicit W(S &AU_IN(a) o) : out(o)
  {
  }

  S &AU_IN(a) out;

  auto add() -> void
  {
    out += "x";
  }

  auto view() const -> Sv
  {
    return out;
  }

  auto size() const -> std::size_t
  {
    return out.size();
  }
};

auto t01(S &s) -> void
{
  auto f = [&s] { s += "x"; };
  using F = decltype(f);
  const std::vector<F> v(2, std::move(f));
}

auto t05(S &s) -> void
{
  std::optional<W> o(W{s});
  W w = o.value_or(W(s));
  w.add();
}

auto t06(S &s) -> void
{
  std::optional<W> o(W{s});
  W w = *o;
  w.add();
}

auto t07(S &s) -> void
{
  std::optional<W> o(W{s});
  const auto p = o;
}

auto t08(S &s) -> void
{
  std::pair<W, int> p(W(s), 1);
  auto q = p;
  q.first.add();
}

auto t09(S &s) -> void
{
  std::vector<W> v{W(s)};
  v[0].add();
}

auto t11(S &s) -> void
{
  std::vector<W> v;
  v.push_back(W(s));
  const auto w = std::vector<W>(v.begin(), v.end());
}

auto t12(S &s) -> std::size_t
{
  std::vector<W> v;
  v.push_back(W(s));
  std::vector<W> w = std::move(v);
  w[0].add();
  return s.size();
}

struct AU_LIFETIME(a) R
{
  explicit R(S &AU_IN(a) o) : out(o)
  {
  }

  S &AU_IN(a) out;

  auto view() const -> Sv
  {
    return out;
  }

  auto add() -> void
  {
    out += "x";
  }

  ~R()
  {
    out += "end";
  }

  R(R &&) = default;
  R(const R &) = delete;
};

auto t20(S &s) -> std::size_t
{
  const Sv v = s;
  {
    R r(s);
  }
  return v.size();
}

auto t21(S &s) -> std::size_t
{
  R r(s);
  s = "x";
  return 1;
}

auto t22() -> int
{
  std::optional<R> r;
  S s = "a";
  r.emplace(s);
  return 0;
}

auto keep(std::vector<Sv AU_IN(b)> &v, const W &AU_IN(b) w) -> void;

auto t23(const W &AU_IN(q) w) -> const S &AU_IN(q)
{
  return w.out;
}

auto t24(S &s) -> std::size_t
{
  const W w(s);
  const S &v = t23(w);
  s.clear();
  return v.size();
}

auto t25(const W &a, const W &AU_IN(z) b) -> const S &AU_IN(z)
{
  return b.out;
}

auto t26(S &s, S &t) -> std::size_t
{
  const W w(s);
  const W x(t);
  const S &v = t25(w, x);
  s.clear();
  return v.size();
}

auto t27(S &s, S &t) -> std::size_t
{
  const W w(s);
  const W x(t);
  const S &v = t25(w, x);
  t.clear();
  return v.size();
}

struct AU_LIFETIME(a) AU_LIFETIME(b) H
{
  const W AU_IN(b) & AU_IN(a) w;

  auto t28() const -> Sv AU_IN(a)
  {
    return w.out;
  }

  auto t29() const -> void
  {
    w.out.clear();
  }
};

auto t30(S &s) -> std::size_t
{
  W w(s);
  const H h{w};
  const Sv v = h.t28();
  w.out.clear();
  return v.size();
}

auto t31(S &s) -> std::size_t
{
  W w(s);
  const H h{w};
  const Sv v = h.t28();
  s.clear();
  return v.size();
}

auto t32(S &s) -> std::size_t
{
  W w(s);
  const auto f = [&w]() -> Sv { return w.out; };
  const Sv v = f();
  w.out.clear();
  return v.size();
}

auto t33(S &s) -> std::size_t
{
  W w(s);
  const auto f = [](const W &x) -> const S & { return x.out; };
  const S &v = f(w);
  s.clear();
  return v.size();
}

auto t34(S &s) -> std::size_t
{
  std::vector<W> v;
  v.push_back(W(s));
  const Sv q = v[0].out;
  s.clear();
  return q.size();
}

auto t35(S &s) -> std::size_t
{
  std::vector<W> v;
  v.push_back(W(s));
  for (const auto &w : v)
  {
    const Sv q = w.out;
    s.clear();
    return q.size();
  }
  return 0;
}

auto t36(S &s) -> std::size_t
{
  std::vector<W> v;
  v.push_back(W(s));
  for (auto &w : v)
  {
    const Sv q = w.out;
    w.add();
    return q.size();
  }
  return 0;
}

struct AU_LIFETIME(a) Sp
{
  std::vector<std::span<int>> AU_IN(a) v;
};

auto t38(std::vector<int> &d) -> int
{
  std::vector<std::span<int>> v;
  v.push_back(std::span<int>(d));
  const std::vector<std::span<int>> w(2, std::span<int>(d));
  w[0][0] = 1;
  return d[0];
}

struct AU_LIFETIME(a) Cnt
{
  int &AU_IN(a) n;

  auto t39() -> void
  {
    ++n;
  }

  auto t40() const -> int
  {
    return n;
  }

  auto t41() -> int
  {
    const int &x = n;
    ++n;
    return x;
  }
};

auto t42() -> int
{
  int k = 0;
  {
    Cnt c{k};
    c.t39();
    c.n += 2;
  }
  return k;
}

auto t43() -> int
{
  int k = 0;
  Cnt c{k};
  int &x = c.n;
  x = 1;
  c.t39();
  return k;
}

auto t44() -> int
{
  int k = 0;
  Cnt c{k};
  k = 5;
  return c.n;
}

auto t45(Cnt c) -> int
{
  return c.n++ + c.n;
}

auto t46(Cnt &AU_IN(q) c) -> int &AU_IN(q)
{
  return c.n;
}

auto t47() -> int
{
  int k = 0;
  Cnt c{k};
  int &x = t46(c);
  k = 3;
  x = 4;
  return k;
}

auto t48(const Cnt &AU_IN(q) c) -> int &AU_IN(q)
{
  return c.n;
}

auto t49(const std::unique_ptr<Cnt> &c) -> void
{
  if (c)
    c->n = 1;
}

struct AU_LIFETIME(a) In
{
  Cnt AU_IN(a) c;

  auto t50() const -> void
  {
    c.n = 1;
  }
};

auto t52() -> int
{
  int k = 0;
  In i{Cnt{k}};
  i.c.t39();
  const int &x = i.c.n;
  i.c.n = 2;
  return x;
}

struct AU_LIFETIME(a) Vir
{
  virtual ~Vir() = default;

  explicit Vir(int &AU_IN(a) q) : n(q)
  {
  }

  Vir(const Vir &) = default;
  int &AU_IN(a) n;

  virtual auto go() -> void
  {
    ++n;
  }
};

struct AU_LIFETIME(a) Vir2 : Vir
{
  using V = Vir;

  explicit Vir2(int &AU_IN(a) q) : Vir(q)
  {
  }

  auto go() -> void override
  {
    n += 2;
  }
};

auto t53() -> int
{
  int k = 0;
  Vir2 v(k);
  Vir &b = v;
  const int &x = k;
  b.go();
  return x;
}

auto t54() -> int
{
  int k = 0;
  Vir2 v(k);
  Vir b = v;
  b.go();
  v.go();
  return k;
}

struct Hides
{
  explicit Hides(const Vir &AU_IN(static) v);
};

template<class T> auto dup(const T &t) -> T
{
  return t;
}

auto t58(S &s) -> void
{
  const W w(s);
  W c = dup(w);
  c.add();
}

auto t60(S &s) -> std::size_t
{
  std::vector<W> v;
  v.push_back(W(s));
  const auto &r = v[0];
  const Sv q = r.out;
  s.clear();
  return q.size();
}

auto t61(S &s) -> std::size_t
{
  const std::optional<W> o(W{s});
  const Sv q = o ? Sv(o->out) : Sv();
  s.clear();
  return q.size();
}

auto t62(const std::vector<W> &AU_IN(q) v) -> Sv AU_IN(q)
{
  return v[0].out;
}

auto t63(S &s) -> std::size_t
{
  std::vector<W> v;
  v.push_back(W(s));
  const Sv q = t62(v);
  s.clear();
  return q.size();
}

struct Base0
{
  S own;
};

auto t64(S &s) -> std::size_t
{
  const std::pair<W, int> p(W(s), 1);
  const Sv q = p.first.view();
  s.clear();
  return q.size();
}

auto t65(S &s, bool b) -> std::size_t
{
  S t;
  const W w(s);
  const W x(t);
  const Sv q = (b ? w : x).view();
  s.clear();
  return q.size();
}

auto t66(S &s) -> std::size_t
{
  const W w(s);
  const W &x = w;
  const W &y = x;
  const Sv q = y.view();
  const Sv z = q.substr(0);
  s.clear();
  return z.size();
}

auto store(std::vector<Sv AU_IN(q)> &v, const W &AU_IN(q) w) -> void
{
  v.push_back(w.out);
}

auto t67(S &s) -> std::size_t
{
  std::vector<Sv> v;
  const W w(s);
  store(v, w);
  s.clear();
  return v.size() + v[0].size();
}

auto t68(S &s) -> std::size_t
{
  const S &(*f)(const W &AU_IN(q)) = nullptr;
  const W w(s);
  return w.size();
}

auto t69(W &w) -> void
{
  S t = "t";
  w.out = std::move(t);
}

auto t70(S &s) -> S
{
  W w(s);
  w.out = std::string("n");
  S q = std::exchange(w.out, S());
  return q;
}

auto t71(std::unique_ptr<int> &p) -> void
{
  struct AU_LIFETIME(a) P
  {
    std::unique_ptr<int> &AU_IN(a) p;
  };

  P x{p};
  const auto q = std::exchange(x.p, nullptr);
  if (x.p)
    *x.p = 1;
}
