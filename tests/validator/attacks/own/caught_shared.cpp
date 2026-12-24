// std::shared_ptr: what it leads to can only be read, and it may be empty.
#include <auxid/validator.hpp>
#include <memory>
#include <string>
#include <string_view>
#include <vector>
#include <optional>
#include <span>
#include <utility>
AU_PROFILE(strict);
using std::shared_ptr;
using std::string;
using std::string_view;
using std::vector;

struct N
{
  int x = 1;
  string s;
  vector<int> v;
  std::unique_ptr<int> u;

  auto set() -> void
  {
    x = 2;
  }

  auto get() const -> int
  {
    return x;
  }
};

struct B
{
  virtual ~B() = default;
};

struct D : B
{
  int y = 1;
};

struct P
{
  int a = 0;
};

struct Q : P
{
  string s;
};

struct W
{
  std::span<int> s;
};

auto change(int &x) -> void
{
  x = 3;
}

auto t01() -> int
{
  const auto p = std::make_shared<int>(1);
  return *p;
}

auto t02(shared_ptr<int> p) -> int
{
  return *p;
}

auto t03(shared_ptr<int> p) -> int
{
  if (!p)
    return 0;
  return *p;
}

auto t04(shared_ptr<int> p) -> int
{
  if (p == nullptr)
    return 0;
  return *p;
}

auto t05() -> void
{
  auto p = std::make_shared<int>(1);
  *p = 2;
}

auto t06() -> void
{
  auto p = std::make_shared<N>();
  p->x = 2;
}

auto t07() -> void
{
  auto p = std::make_shared<N>();
  p->set();
}

auto t08() -> int
{
  auto p = std::make_shared<N>();
  return p->get();
}

auto t09() -> void
{
  auto p = std::make_shared<int>(1);
  change(*p);
}

auto t10() -> void
{
  auto p = std::make_shared<int>(1);
  int &r = *p;
  r = 2;
}

auto t11() -> int
{
  auto p = std::make_shared<int>(1);
  const int &r = *p;
  return r;
}

auto t12() -> int
{
  auto p = std::make_shared<int>(1);
  const int &r = *p;
  p.reset();
  return r;
}

auto t13() -> int
{
  auto p = std::make_shared<int>(1);
  const int &r = *p;
  p = std::make_shared<int>(2);
  return r;
}

auto t14() -> int
{
  auto p = std::make_shared<int>(1);
  auto q = p;
  return *q + *p;
}

auto t15() -> int
{
  auto p = std::make_shared<int>(1);
  auto q = std::move(p);
  return *p;
}

auto t16() -> string
{
  auto p = std::make_shared<N>();
  return std::move(p->s);
}

auto t17() -> string
{
  auto p = std::make_shared<string>("a");
  string s = std::move(*p);
  return s;
}

auto t18() -> void
{
  auto p = std::make_shared<N>();
  p->v.push_back(1);
}

auto t19() -> void
{
  auto p = std::make_shared<N>();
  auto &[a, b, c, d] = *p;
  a = 1;
}

auto t20() -> void
{
  auto p = std::make_shared<N>();
  for (int &i : p->v)
    i = 1;
}

auto t21() -> void
{
  auto p = std::make_shared<vector<int>>();
  (*p)[0] = 1;
}

auto t22() -> int
{
  auto p = std::make_shared<int>(1);
  int *r = p.get();
  return *r;
}

auto t23() -> void
{
  shared_ptr<int> p(new int(1));
}

auto t24(int *x) -> void
{
  shared_ptr<int> p;
  p.reset(x);
}

auto t25() -> void
{
  auto p = std::make_shared<int>(1);
  shared_ptr<int> q(p, nullptr);
}

auto t26() -> void
{
  shared_ptr<int> p(nullptr, [](int *) {});
}

auto t27() -> shared_ptr<B>
{
  return std::make_shared<D>();
}

auto t28() -> shared_ptr<P>
{
  return std::make_shared<Q>();
}

auto t29() -> shared_ptr<D>
{
  const shared_ptr<B> b = std::make_shared<B>();
  return std::static_pointer_cast<D>(b);
}

auto t30() -> shared_ptr<D>
{
  const shared_ptr<B> b = std::make_shared<B>();
  return std::reinterpret_pointer_cast<D>(b);
}

auto t31() -> shared_ptr<int>
{
  const shared_ptr<const int> b = std::make_shared<const int>(1);
  return std::const_pointer_cast<int>(b);
}

auto t32(shared_ptr<int[]> p) -> int
{
  if (!p)
    return 0;
  return p[9];
}

auto t33(shared_ptr<void> p) -> bool
{
  return p == nullptr;
}

auto t34() -> int
{
  auto p = std::make_shared<int>(1);
  shared_ptr<int> q;
  std::swap(p, q);
  return *p;
}


auto t36() -> int
{
  auto p = std::make_shared<int>(1);
  shared_ptr<int> q;
  p = q;
  return *p;
}

auto t37() -> int
{
  shared_ptr<int> q;
  {
    auto p = std::make_shared<int>(1);
    q = p;
  }
  return *q;
}

auto t38() -> string_view
{
  auto p = std::make_shared<string>("a");
  return *p;
}

auto t39() -> shared_ptr<string_view>
{
  string s = "a";
  const string_view v = s;
  return std::make_shared<string_view>(v);
}

auto t40() -> void
{
  auto u = std::make_unique<int>(1);
  shared_ptr<int> p = std::move(u);
}

auto t41() -> void
{
  auto p = std::make_shared<N>();
  auto f = [p] { p->x = 1; };
  f();
}

auto t42() -> int
{
  auto p = std::make_shared<N>();
  auto f = [p] { return p->x; };
  return f();
}

auto t43() -> int
{
  auto p = std::make_shared<N>();
  return *p->u;
}

auto t44(const shared_ptr<N> &p) -> void
{
  if (p && p->u)
  {
    *p->u = 3;
  }
}

auto t45(const vector<shared_ptr<int>> &v) -> int
{
  int n = 0;
  for (const auto &p : v)
    if (p)
      n += *p;
  return n;
}

auto t46(vector<shared_ptr<int>> &v) -> void
{
  for (auto &p : v)
    if (p)
      *p = 2;
}

auto t47(shared_ptr<W> w) -> void
{
  if (w)
    w->s[0] = 1;
}

auto t48() -> void
{
  auto p = std::make_shared<N>();
  N &n = const_cast<N &>(*p);
  n.x = 1;
}

auto t49(shared_ptr<int> p, shared_ptr<int> q) -> bool
{
  return p == q;
}

auto t50(std::weak_ptr<int> p) -> bool
{
  return p.expired();
}

auto t51() -> long
{
  auto p = std::make_shared<int>(1);
  return p.use_count();
}

auto t52(std::optional<shared_ptr<int>> &o) -> void
{
  if (o && *o)
    **o = 1;
}

auto t53(shared_ptr<shared_ptr<int>> p) -> void
{
  if (p)
    p->reset();
}

auto t54(shared_ptr<int> p) -> int
{
  while (p)
  {
    const int r = *p;
    p.reset();
    return r;
  }
  return 0;
}

auto t55() -> void
{
  auto p = std::make_shared<int>(1);
  auto *q = &*p;
  *q = 1;
}

auto t56() -> void
{
  auto p = std::make_shared<int>(1);
  std::span<int> s(&*p, 1);
  s[0] = 2;
}

auto t57() -> void
{
  auto p = std::make_shared<vector<int>>(3);
  std::span<int> s = *p;
  s[0] = 2;
}

auto t58() -> void
{
  auto p = std::make_shared<int>(1);
  ++*p;
}

auto t59() -> void
{
  auto p = std::make_shared<N>();
  auto f = [&r = *p] { r.x = 1; };
  f();
}

auto t60() -> void
{
  auto p = std::make_shared<N>();
  std::swap(p->x, p->x);
}

auto t61() -> void
{
  auto p = std::make_shared<int>(1);
  int n = 0;
  (n ? n : *p) = 2;
}
