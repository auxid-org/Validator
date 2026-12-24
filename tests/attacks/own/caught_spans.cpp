// Spans that can change their elements, as members and in lambdas.
#include <auxid/validator.hpp>
#include <memory>
#include <span>
#include <string>
#include <utility>
#include <vector>
AU_PROFILE(strict);
using V = std::vector<int>;
using Sp = std::span<int>;

struct AU_LIFETIME(a) W
{
  explicit W(Sp AU_IN(a) s) : sp(s)
  {
  }

  Sp AU_IN(a) sp;
  int n = 0;

  auto set(int x) -> void
  {
    sp[0] = x;
  }

  auto get() const -> int
  {
    return sp[0];
  }

  auto all() -> Sp
  {
    return sp;
  }

  auto one() -> int &
  {
    return sp[0];
  }

  auto peek() const -> const int &
  {
    return sp[0];
  }

  auto t01() const -> void
  {
    sp[0] = 1;
  }

  auto t02() -> Sp AU_IN(a)
  {
    return sp;
  }

  auto t03() -> int &AU_IN(a)
  {
    return sp[0];
  }

  auto t04() const -> Sp
  {
    return sp;
  }

  auto t05() -> int
  {
    const int &x = sp[0];
    sp[0] = 2;
    return x;
  }

  auto t06() -> int
  {
    const int &x = sp[0];
    set(2);
    return x;
  }

  auto t07() -> Sp
  {
    return std::move(sp);
  }

  auto t08() const -> void
  {
    for (auto &x : sp)
      x = 1;
  }

  auto t09() -> void
  {
    for (auto &x : sp)
      x = 1;
  }

  auto t10() const -> void
  {
    const Sp q = sp;
    q[0] = 1;
  }

  auto t11() const -> void
  {
    sp.first(1)[0] = 1;
  }

  auto t12() -> void
  {
    sp.first(1)[0] = 1;
    sp.back() = 2;
  }

  auto t13() const -> void
  {
    sp.front() = 1;
    *sp.data() = 1;
  }

  auto t14() const -> int
  {
    int t = 0;
    for (const auto &x : sp)
      t += x % 3;
    return t;
  }

  auto t15() const -> void
  {
    for (int &x : sp.subspan(0))
      x = 2;
  }
};

struct AU_LIFETIME(a) Ag
{
  Sp AU_IN(a) sp;
};

auto t20() -> int
{
  V v{1};
  W w(v);
  w.set(2);
  w.sp[0] = 3;
  return v[0];
}

auto t21() -> int
{
  V v{1};
  W w(v);
  const int &x = v[0];
  w.set(2);
  return x;
}

auto t22() -> int
{
  V v{1};
  W w(v);
  v.push_back(1);
  w.set(2);
  return 0;
}

auto t23() -> int
{
  V v{1};
  W a(v);
  W b(v);
  a.set(1);
  b.set(1);
  return 0;
}

auto t24() -> int
{
  V v{1};
  W a(v);
  W b = a;
  a.set(1);
  b.set(1);
  return 0;
}

auto t25() -> int
{
  V v{1};
  W a(v);
  W b = std::move(a);
  b.set(1);
  return v[0];
}

auto t26() -> int
{
  V v{1};
  W a(v);
  const Sp q = a.sp;
  a.set(1);
  return q[0];
}

auto t27() -> int
{
  V v{1};
  W a(v);
  const int &x = a.one();
  a.set(1);
  return x;
}

auto t28() -> int
{
  V v{1};
  W a(v);
  const int &x = a.peek();
  v.clear();
  return x;
}

auto t29() -> int
{
  V v{1};
  W a(v);
  const Sp q = a.all();
  v.clear();
  return q[0];
}

auto t30(Sp s) -> int
{
  Ag a{s};
  a.sp[0] = 1;
  s[0] = 2;
  return s[0];
}

auto t31(Sp s) -> int
{
  Ag a{s};
  s[0] = 2;
  a.sp[0] = 1;
  return s[0];
}

auto t32(Sp s) -> int
{
  W a(s);
  s[0] = 2;
  a.sp[0] = 1;
  return s[0];
}

auto t33() -> Ag AU_IN(static)
{
  V v{1};
  return Ag{v};
}

auto t34(const W &w) -> void
{
  w.sp[0] = 1;
}

auto t35(const W &w) -> int
{
  return w.sp[0] + w.get();
}

auto t36(const std::vector<W> &v) -> void
{
  v[0].sp[0] = 1;
}

auto t37(W &w) -> void
{
  const W &c = w;
  c.sp[0] = 1;
}

struct AU_LIFETIME(a) Ct
{
  explicit Ct(Sp AU_IN(a) s) : sp(s), first(s[0])
  {
  }

  Sp AU_IN(a) sp;
  int first;
};

struct AU_LIFETIME(a) Ct2
{
  explicit Ct2(Sp AU_IN(a) s) : x(s), y(s)
  {
  }

  Sp AU_IN(a) x;
  Sp AU_IN(a) y;
};

struct AU_LIFETIME(a) Ct3
{
  explicit Ct3(V &AU_IN(a) v) : x(v), y(v)
  {
  }

  Sp AU_IN(a) x;
  Sp AU_IN(a) y;
};

struct AU_LIFETIME(a) Ct4
{
  explicit Ct4(V &AU_IN(a) v) : x(v)
  {
  }

  Sp AU_IN(a) x;
};

struct AU_LIFETIME(a) Ct5
{
  explicit Ct5(V v) : own(std::move(v)), x(own)
  {
  }

  V own;
  Sp AU_IN(a) x;
};

struct NoL
{
  Sp sp;
};

struct St
{
  Sp AU_IN(static) sp;
};

struct AU_LIFETIME(a) AU_LIFETIME(b) Two
{
  Sp AU_IN(a) x;
  Sp AU_IN(b) y;

  auto t45() -> void
  {
    x = std::move(y);
    y = {};
  }
};

auto t46(W &a, W &b) -> void
{
  a.sp = std::move(b.sp);
  b.sp = {};
}

auto t47(W AU_IN(q) & a, W AU_IN(q) & b) -> void
{
  a.sp = std::move(b.sp);
  b.sp = {};
}

auto t48(W AU_IN(q) & a, W AU_IN(q) & b) -> void
{
  a.sp = b.sp;
}

auto t49(W AU_IN(q) & a, V &AU_IN(q) v) -> void
{
  a.sp = Sp(v);
  v.clear();
}

auto t50() -> int
{
  V v{1};
  W w(v);
  {
    V u{1};
    w.sp = Sp(u);
  }
  return w.get();
}

auto t52(Sp s) -> void
{
  const auto f = [s] { s[0] = 1; };
  f();
  s[0] = 2;
}

auto t53(Sp s) -> int
{
  const auto f = [s] { s[0] = 1; };
  const int &x = s[0];
  f();
  return x;
}

auto t54(Sp s) -> int
{
  const auto f = [&s] { s[0] = 1; };
  const int &x = s[0];
  f();
  return x;
}

auto t55(Sp s) -> int
{
  const auto f = [&s] { return s[0]; };
  s[0] = 4;
  return f();
}

auto t56(Sp s) -> int
{
  const auto f = [s] { s[0] = 1; };
  const auto g = f;
  g();
  f();
  return 0;
}

auto t57() -> int
{
  V v{1};
  const Sp s = v;
  const auto f = [s] { return s[0]; };
  v.clear();
  return f();
}

auto t58(Sp s) -> int
{
  const auto f = [t = std::move(s)] {
    t[0] = 1;
    return t[0];
  };
  return f();
}

auto t59(Sp s) -> int
{
  const auto f = [](Sp t) { t[0] = 1; };
  f(s);
  f(s);
  return s[0];
}

auto t60(Sp s) -> int
{
  const auto f = [](Sp t, Sp u) {
    t[0] = 1;
    u[0] = 2;
  };
  f(s, s);
  return s[0];
}

auto t61() -> int
{
  V v{1};
  Sp k;
  const auto f = [&k](Sp t) { k = std::move(t); };
  f(v);
  v.clear();
  return k[0];
}

auto t62() -> int
{
  V v{1};
  Sp k;
  {
    V u{1};
    const auto f = [&k](Sp t) { k = std::move(t); };
    f(u);
  }
  return k.empty() ? 0 : k[0];
}

auto t63() -> int
{
  V v{1};
  Sp k;
  const auto f = [&k](Sp t) { k = t; };
  f(v);
  return k[0];
}

auto t64(Sp s) -> int
{
  const auto f = [s](int i) -> int & { return s.front(); };
  int &a = f(0);
  int &b = f(0);
  a = 1;
  b = 2;
  return a;
}

auto t65(Sp s) -> void
{
  auto f = [s] { return s; };
  const Sp q = f();
  q[0] = 1;
}

auto t66(W &w) -> void
{
  const auto f = [&w] { w.sp[0] = 1; };
  const int &x = w.sp[0];
  f();
  if (x)
    return;
}

auto t67(W w) -> void
{
  const auto f = [w = std::move(w)] { w.sp[0] = 1; };
  f();
}

auto t68(W w) -> void
{
  auto f = [w = std::move(w)]() mutable { w.sp[0] = 1; };
  f();
}

auto each(Sp s, const auto &f) -> void
{
  for (int &x : s)
    f(x);
}

auto t69(Sp s) -> void
{
  each(s, [s](int &x) { s[0] = x; });
}

auto t70(Sp s, Sp t) -> void
{
  each(s, [t](int &x) { t[0] = x; });
}

struct AU_LIFETIME(a) D : W
{
  explicit D(Sp AU_IN(a) s) : W(s)
  {
  }

  auto t71() const -> void
  {
    sp[0] = 1;
  }
};

auto t72(D &d) -> void
{
  const W &w = d;
  w.sp[0] = 1;
}

struct AU_LIFETIME(a) In
{
  W AU_IN(a) w;

  auto t73() const -> void
  {
    w.sp[0] = 1;
  }
};

auto t74(Sp s) -> int
{
  W w(s);
  W &r = w;
  const int &x = r.sp[0];
  r.set(1);
  return x;
}

auto t75(W &w) -> int
{
  Sp a = w.sp;
  Sp b = w.sp;
  a[0] = 1;
  b[0] = 2;
  return 1;
}

auto t76(const std::unique_ptr<W> &p) -> void
{
  if (p)
    p->sp[0] = 1;
}

auto t77(Sp AU_IN(q) s) -> W AU_IN(q)
{
  return W(s);
}

auto t78(Sp AU_IN(q) s) -> W AU_IN(q)
{
  W w(s);
  w.set(1);
  return w;
}

auto t79(Sp AU_IN(q) s) -> Ag AU_IN(q)
{
  return Ag{s};
}

auto t80() -> int
{
  V v{1};
  W w = t77(v);
  v.clear();
  return w.get();
}

auto t81(Sp s) -> std::span<const int>
{
  return s;
}

auto t82(const W &AU_IN(q) w) -> std::span<const int> AU_IN(q)
{
  return w.sp;
}

auto t83() -> int
{
  V v{1};
  W w(v);
  const auto c = t82(w);
  w.set(1);
  return c[0];
}

auto t84() -> int
{
  V v{1};
  W w(v);
  const auto c = t82(w);
  v.clear();
  return c[0];
}

auto t90(Sp AU_IN(q) s) -> int &AU_IN(q)
{
  return s[0];
}

auto t91() -> int
{
  V v{1};
  int *p = nullptr;
  const Sp *q = nullptr;
  {
    const Sp s = v;
    q = &s;
  }
  if (q)
    return 1;
  return p == nullptr;
}

auto t92() -> int
{
  V v{1};
  Sp k;
  {
    Sp s = v;
    k = s;
  }
  return k[0];
}

auto t93() -> int
{
  V v{1};
  Sp k;
  {
    Sp s = v;
    k = s.first(1);
  }
  k[0] = 2;
  return v[0];
}

auto t94() -> int
{
  Sp k;
  {
    V v{1};
    Sp s = v;
    k = s.first(1);
  }
  k[0] = 2;
  return 1;
}

auto t95() -> int
{
  V v{1};
  Sp k;
  {
    Sp s = v;
    k = s.first(1);
  }
  v.clear();
  return k[0];
}

auto t96() -> int
{
  V v{1};
  Sp s = v;
  Sp k = s.first(1);
  s = {};
  k[0] = 1;
  return v[0];
}

auto t97() -> int
{
  V v{1};
  Sp s = v;
  const auto f = [&s] { return s[0]; };
  V u{1};
  {
    Sp t = u;
    const auto g = [&t] { return t[0]; };
    return f() + g();
  }
}

auto mk(Sp AU_IN(q) s)
{
  return [s] { return s[0]; };
}

auto t98() -> int
{
  V v{1};
  const auto f = mk(v);
  v.clear();
  return f();
}

auto t99() -> int
{
  V v{1};
  int n = 0;
  for (int i = 0; i < 3; ++i)
  {
    const Sp s = v;
    W w(s);
    w.set(i);
    n += w.get() % 3;
  }
  return n;
}

struct AU_LIFETIME(a) Own
{
  int own[2]{};
  Sp AU_IN(a) sp;
};

auto t100(V &v) -> int
{
  Own o{{1, 2}, v};
  const auto f = [&o] { o.sp = o.own; };
  f();
  Own p = std::move(o);
  return p.sp[0];
}

auto t101(V &v) -> void
{
  W w(v);
  const auto f = [&w] {
    w.sp[0] = 1;
    w.set(2);
  };
  f();
  f();
  w.set(1);
}

auto t102(V &v, V &u) -> int
{
  W w(v);
  {
    V x{1};
    const auto f = [&w, &x] { w.sp = x; };
    f();
  }
  return w.get() + u[0];
}

auto t103(std::string &s) -> void
{
  struct AU_LIFETIME(a) R
  {
    std::string &AU_IN(a) out;
    std::string name;
  };

  R r{s, "n"};
  const auto f = [&r] { r.out += r.name; };
  f();
  r.out += "x";
}

auto t104(Sp AU_IN(q) s) -> Sp AU_IN(q)
{
  const Sp k = s.first(1);
  return k;
}

auto t105() -> int
{
  V v{1};
  const Sp k = t104(v);
  v.clear();
  return k[0];
}

auto t106(std::vector<W AU_IN(q)> &o, Sp AU_IN(q) s) -> void
{
  o.push_back(W(s));
}

auto t107() -> int
{
  std::vector<W> o;
  {
    V v{1};
    t106(o, v);
  }
  return o[0].get();
}

auto t108() -> int
{
  std::vector<W> o;
  V v{1};
  t106(o, v);
  t106(o, v);
  o[0].set(1);
  return o[1].get();
}

struct AU_LIFETIME(a) RB
{
  std::string &AU_IN(a) out;

  explicit RB(std::string &AU_IN(a) o) : out(o)
  {
  }
};

struct AU_LIFETIME(a) RD : RB
{
  using RB::out;

  explicit RD(std::string &AU_IN(a) o) : RB(o)
  {
  }

  auto t110() const -> void
  {
    out += "x";
  }

  auto t111() const -> void
  {
    this->out += "x";
  }

  auto t112() const -> void
  {
    RB::out.clear();
  }
};

struct AU_LIFETIME(a) RE : RD
{
  explicit RE(std::string &AU_IN(a) o) : RD(o)
  {
  }

  auto t113() const -> void
  {
    out += "x";
  }

  auto go() -> void
  {
    out += "x";
  }
};

auto t114(const RE &r) -> void
{
  r.out += "x";
}

auto t115(const RE &r) -> void
{
  static_cast<const RB &>(r).out += "x";
}

auto t116(RE &r) -> void
{
  r.out += "x";
  r.go();
}

auto t117(const RE &r) -> void
{
  const auto f = [&r] { r.out += "x"; };
  f();
}

auto t118(const RE &r) -> void
{
  const auto *p = &r;
  p->out += "x";
}

auto t119(const RE &r) -> void
{
  auto &[x] = static_cast<const RB &>(r);
  x += "x";
}

auto t120(const D &d) -> void
{
  for (int &x : d.sp)
    x = 1;
}

auto t121(const std::vector<RE> &v) -> void
{
  for (const auto &r : v)
    r.out += "x";
}

auto t122(std::string &s) -> void
{
  const RE r(s);
  r.out += "x";
}

auto t123(std::string &s) -> void
{
  (RE(s)).out += "x";
}
