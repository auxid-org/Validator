// Objects with a reference that is not const, used in every way that would give two ways to make a change.
#include <auxid/validator.hpp>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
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
  int n = 0;

  auto add(Sv t) -> void
  {
    out += t;
  }

  auto size() const -> std::size_t
  {
    return out.size();
  }

  auto view() const -> Sv
  {
    return out;
  }

  auto get() -> S &
  {
    return out;
  }

  auto t01() const -> void
  {
    out += "x";
  }

  auto t02() -> S &AU_IN(a)
  {
    return out;
  }

  auto t03() const -> Sv AU_IN(a)
  {
    return out;
  }

  auto t04() -> std::size_t
  {
    const Sv v = out;
    out.clear();
    return v.size();
  }

  auto t05() -> std::size_t
  {
    const Sv v = out;
    add("x");
    return v.size();
  }

  auto t06() -> S
  {
    return std::move(out);
  }

  auto t07() -> S
  {
    return std::exchange(out, "");
  }
};

struct AU_LIFETIME(a) Agg
{
  S &AU_IN(a) out;
  int n = 0;
};

auto t10() -> std::size_t
{
  S s = "a";
  W w(s);
  w.add("b");
  w.out += "c";
  return s.size();
}

auto t11() -> std::size_t
{
  S s = "a";
  W w(s);
  const Sv v = s;
  w.add("b");
  return v.size();
}

auto t12() -> std::size_t
{
  S s = "a";
  W w(s);
  s = "x";
  w.add("b");
  return s.size();
}

auto t13() -> std::size_t
{
  S s = "a";
  W w(s);
  const auto n = s.size();
  w.add("b");
  return n;
}

auto t14() -> std::size_t
{
  S s = "a";
  W a(s);
  W b(s);
  a.add("x");
  b.add("y");
  return s.size();
}

auto t15() -> std::size_t
{
  S s = "a";
  W a(s);
  W b = a;
  a.add("x");
  b.add("y");
  return s.size();
}

auto t16() -> std::size_t
{
  S s = "a";
  W a(s);
  W b = std::move(a);
  b.add("y");
  return s.size();
}

auto t17() -> std::size_t
{
  S s = "a";
  W a(s);
  W b = std::move(a);
  a.add("y");
  return s.size();
}

auto t18() -> std::size_t
{
  S s = "a";
  W w(s);
  const Sv v = w.view();
  w.add("y");
  return v.size();
}

auto t19() -> std::size_t
{
  S s = "a";
  W w(s);
  const Sv v = w.out;
  w.out.clear();
  return v.size();
}

auto t20() -> std::size_t
{
  S s = "a";
  W w(s);
  auto &x = w.get();
  auto &y = w.get();
  x = "x";
  y = "y";
  return s.size();
}

auto t21() -> std::size_t
{
  S s = "a";
  W w(s);
  auto &x = w.out;
  w.add("long");
  x = "x";
  return s.size();
}

auto t22() -> int
{
  std::vector<W> o;
  {
    S s = "a";
    o.push_back(W(s));
  }
  return o.empty() ? 0 : static_cast<int>(o[0].size() % 9);
}

auto mk(S &AU_IN(a) s) -> W AU_IN(a)
{
  return W(s);
}

auto t23() -> std::size_t
{
  S s = "a";
  W w = mk(s);
  const W c = w;
  w.add("x");
  return c.size();
}

auto t24(const W &w) -> void
{
  W c = w;
  c.add("x");
}

auto t25(const W &w) -> void
{
  w.out += "x";
}

auto t26(const W &w) -> std::size_t
{
  return w.out.size() + w.size();
}

auto t27(W w) -> void
{
  w.add("x");
}

auto t28(S &s) -> void
{
  t27(W(s));
  s += "x";
}

auto t29() -> std::size_t
{
  S s = "a";
  W w(s);
  t27(w);
  return s.size();
}

auto t30() -> std::size_t
{
  S s = "a";
  std::vector<W> v;
  v.push_back(W(s));
  std::vector<W> u = v;
  return s.size();
}

auto t31() -> std::size_t
{
  S s = "a";
  std::vector<W> v;
  v.push_back(W(s));
  v[0].add("x");
  return s.size();
}

auto t32() -> std::size_t
{
  S s = "a";
  std::vector<W> v;
  v.push_back(W(s));
  const Sv q = v[0].view();
  v[0].add("x");
  return q.size();
}

auto t33() -> std::size_t
{
  S s = "a";
  std::vector<W> v;
  v.push_back(W(s));
  const Sv q = v[0].out;
  v[0].out = "x";
  return q.size();
}

auto t34() -> std::size_t
{
  S s = "a";
  const std::vector<W> v(2, W(s));
  return s.size();
}

auto t35() -> std::size_t
{
  S s = "a";
  W w(s);
  const S x = std::move(w.out);
  return x.size();
}

auto t36() -> std::size_t
{
  S s = "a";
  W w(s);
  auto &r = w.out;
  const S x = std::move(r);
  return x.size();
}

struct AU_LIFETIME(a) Vs
{
  std::vector<S> &AU_IN(a) v;

  auto t37() -> S
  {
    return std::move(v.back());
  }
};

auto t38(std::vector<S> &v) -> S
{
  Vs x{v};
  return std::move(x.v.back());
}

auto t39(std::vector<S> &v) -> S
{
  Vs x{v};
  auto &r = x.v[0];
  return std::move(r);
}

auto t40(std::vector<S> &v) -> void
{
  Vs x{v};
  for (auto &s : x.v)
  {
    const S q = std::move(s);
  }
}

auto t41(std::vector<int> &v) -> int
{
  struct AU_LIFETIME(a) I
  {
    std::vector<int> &AU_IN(a) v;
  };

  I i{v};
  auto it = i.v.begin();
  if (it == i.v.end())
    return 0;
  i.v.push_back(1);
  return *it;
}

auto t42(S &s) -> std::size_t
{
  Agg a{s};
  a.out += "x";
  Agg b{a.out};
  b.out += "y";
  a.out += "z";
  return s.size();
}

auto t43(S &s) -> std::size_t
{
  Agg a{s};
  Agg b{a.out};
  a.out += "z";
  b.out += "y";
  return s.size();
}

auto t44(S &s) -> std::size_t
{
  Agg a{s};
  Agg b{s};
  a.out += "z";
  b.out += "z";
  return s.size();
}

auto t45() -> Agg AU_IN(static)
{
  S s = "x";
  return Agg{s};
}

struct NoLt
{
  S &out;
};

struct Stat
{
  S &AU_IN(static) out;
};

struct AU_LIFETIME(a) Views
{
  std::vector<Sv> &AU_IN(a) out;
};

struct AU_LIFETIME(a) Ptr
{
  S *AU_IN(a) out;
};

struct AU_LIFETIME(a) Dup
{
  S &AU_IN(a) out;

  explicit Dup(S &AU_IN(a) o) : out(o)
  {
  }

  Dup(const Dup AU_IN(a) & d) : out(d.out)
  {
  }
};

struct AU_LIFETIME(a) Self
{
  S own;
  S &AU_IN(a) out;

  Self() : own("x"), out(own)
  {
  }
};

struct AU_LIFETIME(a) Twice
{
  S &AU_IN(a) x;
  S &AU_IN(a) y;

  explicit Twice(S &AU_IN(a) o) : x(o), y(o)
  {
  }

  auto t52() -> std::size_t
  {
    const Sv v = x;
    y.clear();
    return v.size();
  }
};

auto t53(S &s) -> void
{
  Twice t(s);
  t.x += "a";
}

auto two(S &a, S &b) -> std::size_t
{
  const Sv v = a;
  b.clear();
  return v.size();
}

auto t54(W &w) -> std::size_t
{
  return two(w.out, w.out);
}

auto t55(W &w, S &s) -> std::size_t
{
  return two(w.out, s);
}

auto t56(S &s) -> std::size_t
{
  W w(s);
  return two(w.out, s);
}

auto t57(S &s) -> std::size_t
{
  W w(s);
  const auto f = [&w] { w.add("x"); };
  const Sv v = w.view();
  f();
  return v.size();
}

auto t58(S &s) -> std::size_t
{
  W w(s);
  const auto f = [w] { return w.size(); };
  w.add("x");
  return f();
}

auto t59(S &s) -> std::size_t
{
  W w(s);
  auto f = [w = std::move(w)]() mutable { w.add("x"); };
  const Sv v = s;
  f();
  return v.size();
}

auto t60(std::unique_ptr<int> &p) -> int
{
  struct AU_LIFETIME(a) P
  {
    std::unique_ptr<int> &AU_IN(a) p;

    auto drop() -> void
    {
      p.reset();
    }
  };

  P x{p};
  if (!x.p)
    return 0;
  x.drop();
  return *x.p;
}

auto t61(std::unique_ptr<int> &p) -> int
{
  struct AU_LIFETIME(a) P
  {
    std::unique_ptr<int> &AU_IN(a) p;
  };

  if (!p)
    return 0;
  P x{p};
  x.p.reset();
  return *p;
}

struct AU_LIFETIME(a) Der : W
{
  explicit Der(S &AU_IN(a) o) : W(o)
  {
  }

  auto t62() -> std::size_t
  {
    const Sv v = out;
    add("x");
    return v.size();
  }
};

auto t63(S &s) -> void
{
  Der d(s);
  W c = d;
  c.add("x");
  d.add("x");
}

auto t64(S &s) -> std::size_t
{
  W w(s);
  auto &[out, n] = w;
  const Sv v = out;
  w.add("x");
  return v.size();
}

auto t65(S &s) -> void
{
  W w(s);
  auto [out, n] = w;
  out = "x";
}

template<class T> struct Box
{
  T value;

  auto copy() const -> Box
  {
    return *this;
  }

  auto t66() const -> T
  {
    return value;
  }
};

auto t67(S &s) -> void
{
  const Box<W> b{W(s)};
  const Box<W> c = b.copy();
}

auto t69(S &s, bool b) -> std::size_t
{
  S t = "t";
  W w(b ? s : t);
  t.clear();
  w.add("x");
  return s.size();
}

auto t70(S &s) -> std::size_t
{
  const W w(s);
  const W &x = w;
  const Sv v = x.view();
  s.clear();
  return v.size();
}

auto t71(S &s) -> int
{
  const W &w = W(s);
  s.clear();
  return static_cast<int>(w.size() % 9);
}

auto t72(S &s) -> int
{
  W w(s);
  AU_TRUSTED("x")
  {
    w.add("x");
  }
  return w.n;
}

auto t73(S &s) -> std::size_t
{
  W w(s);
  const Sv v = w.out;
  AU_TRUSTED("x")
  {
    w.add("x");
  }
  return v.size();
}

auto t74(S &s) -> std::size_t
{
  W w(s);
  w.out = w.out + "x";
  w.out = "y";
  w.n = 3;
  return w.out.size() + static_cast<std::size_t>(w.n);
}

auto t75(std::vector<W> AU_IN(a) & v, S &AU_IN(a) s) -> void
{
  v.push_back(W(s));
  s.clear();
}
