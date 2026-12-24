// std::shared_ptr: copies, borrows that outlive it, lambdas and lists.
#include <auxid/validator.hpp>
#include <functional>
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

struct AU_LIFETIME(a) R
{
  const string &AU_IN(a) s;
};

struct AU_LIFETIME(a) M
{
  string &AU_IN(a) s;

  auto set() -> void
  {
    s = "x";
  }
};

struct AU_LIFETIME(a) Dr
{
  const string &AU_IN(a) s;

  Dr(const string &AU_IN(a) x) : s(x)
  {
  }

  ~Dr()
  {
    const auto n = s.size();
    (void) n;
  }
};

struct Node
{
  int v = 0;
  shared_ptr<Node> next;
};

struct H
{
  shared_ptr<int> p = std::make_shared<int>(1);

  auto get() const -> const int &
  {
    static constexpr int z = 0;
    return p ? *p : z;
  }

  auto drop() -> void
  {
    p.reset();
  }
};

template<typename T> auto first(T &t) -> void
{
  *t = 1;
}

template<typename T> auto rd(const T &t) -> int
{
  return t ? *t : 0;
}

auto two(const int &a, shared_ptr<int> &p) -> int
{
  p.reset();
  return a;
}

auto ref(shared_ptr<string> &p) -> const string &
{
  static const string e;
  return p ? *p : e;
}

auto t01() -> std::size_t
{
  shared_ptr<R> k;
  {
    string s = "a";
    k = std::make_shared<R>(R{s});
  }
  return k ? k->s.size() : 0;
}

auto t02() -> std::size_t
{
  string s = "a";
  auto k = std::make_shared<R>(R{s});
  s = "b";
  return k->s.size();
}

auto t03() -> void
{
  string s = "a";
  auto k = std::make_shared<M>(M{s});
  k->set();
}

auto t04() -> void
{
  string s = "a";
  auto k = std::make_shared<M>(M{s});
  k->s = "b";
}

auto t05() -> void
{
  auto p = std::make_shared<int>(1);
  first(p);
}

auto t06() -> int
{
  auto p = std::make_shared<int>(1);
  return rd(p);
}

auto t07() -> int
{
  auto p = std::make_shared<int>(1);
  return two(*p, p);
}

auto t08() -> int
{
  auto p = std::make_shared<int>(1);
  auto q = p;
  return two(*p, q);
}

auto t09() -> std::size_t
{
  auto p = std::make_shared<string>("a");
  const string &s = ref(p);
  p.reset();
  return s.size();
}

auto t10() -> int
{
  H h;
  const int &r = h.get();
  h.drop();
  return r;
}

auto t11() -> int
{
  Node n;
  n.next = std::make_shared<Node>();
  return n.next->v;
}

auto t12() -> void
{
  Node n;
  n.next = std::make_shared<Node>();
  n.next->next = n.next;
}

auto t13(shared_ptr<Node> n) -> int
{
  int s = 0;
  while (n)
  {
    s += n->v;
    n = n->next;
  }
  return s;
}

auto t14(shared_ptr<Node> n) -> int
{
  int s = 0;
  const Node *c = n ? &*n : nullptr;
  n.reset();
  if (c)
    s = c->v;
  return s;
}

auto t15() -> int
{
  const int &r = *std::make_shared<int>(1);
  return r;
}

auto t16() -> int
{
  return *std::make_shared<int>(1);
}

auto t17() -> std::size_t
{
  const string_view v = *std::make_shared<string>("a");
  return v.size();
}

auto t18() -> std::size_t
{
  auto p = std::make_shared<string>("a");
  const string_view v = *p;
  auto q = std::move(p);
  return v.size();
}

auto t19() -> std::size_t
{
  auto p = std::make_shared<string>("a");
  const string_view v = *p;
  {
    auto q = p;
  }
  return v.size();
}

auto t20() -> int
{
  vector<shared_ptr<int>> v;
  v.push_back(std::make_shared<int>(1));
  const auto &p = v[0];
  const int &r = p ? *p : 0;
  v.clear();
  return r;
}

auto t21() -> int
{
  vector<shared_ptr<int>> v;
  v.push_back(std::make_shared<int>(1));
  const auto &p = v[0];
  if (!p)
    return 0;
  const int &r = *p;
  v.clear();
  return r;
}

auto t22() -> void
{
  auto p = std::make_shared<int>(1);
  auto f = [&] { p.reset(); };
  const int &r = *p;
  f();
  const int x = r;
  (void) x;
}

auto t23() -> int
{
  auto p = std::make_shared<int>(1);
  auto f = [&] { p.reset(); };
  f();
  return *p;
}

auto t24(shared_ptr<int> &p, shared_ptr<int> &q) -> int
{
  if (!p)
    return 0;
  q.reset();
  return *p;
}

auto t25(shared_ptr<int> p) -> int
{
  if (p)
  {
    shared_ptr<int> q;
    p = std::move(q);
    return *p;
  }
  return 0;
}

auto t26(shared_ptr<int> p) -> int
{
  shared_ptr<int> q = p;
  if (q)
    return *p;
  return 0;
}

auto t27(shared_ptr<int> p) -> int
{
  if (p.use_count() > 0)
    return *p;
  return 0;
}

auto t28() -> void
{
  auto p = std::make_shared<std::pair<int, int>>(1, 2);
  p->first = 3;
}

auto t29() -> void
{
  auto p = std::make_shared<std::optional<int>>(1);
  **p = 3;
}

auto t30() -> void
{
  auto p = std::make_shared<std::unique_ptr<int>>(std::make_unique<int>(1));
  auto u = std::move(*p);
}

auto t31() -> void
{
  auto u = std::make_unique<shared_ptr<int>>(std::make_shared<int>(1));
  if (*u)
    **u = 1;
}

auto t32() -> void
{
  auto p = std::make_shared<const int>(1);
  shared_ptr<const int> q = p;
  (void) q;
}

auto t33() -> void
{
  shared_ptr<int> p = std::make_unique<int>(1);
  if (p)
    *p = 1;
}

auto t34() -> void
{
  std::unique_ptr<R> u;
  {
    string s = "a";
    u = std::make_unique<R>(R{s});
  }
  shared_ptr<R> q = std::move(u);
}

auto t35() -> std::size_t
{
  string s = "a";
  auto p = std::make_shared<string_view>(s);
  auto q = p;
  s = "b";
  return q->size();
}

auto t36() -> void
{
  auto n = 0;
  auto l = [&n] { ++n; };
  auto p = std::make_shared<decltype(l)>(l);
  (*p)();
}

auto t37() -> void
{
  auto n = 0;
  auto l = [&n]() mutable { ++n; };
  auto p = std::make_shared<decltype(l)>(l);
  auto q = p;
  (*p)();
  (*q)();
}

auto t38() -> void
{
  auto p = std::make_shared<vector<int>>(3);
  for (const int i : *p)
    p.reset();
}

auto t39() -> void
{
  auto p = std::make_shared<vector<int>>(3);
  for (auto it = p->begin(); it != p->end(); ++it)
    *it = 1;
}

auto t40() -> int
{
  shared_ptr<int> p = nullptr;
  return *p;
}

auto t41() -> void
{
  shared_ptr<int> p = std::make_shared<int>(1);
  shared_ptr<int> &q = p;
  *q = 2;
}

auto t42() -> shared_ptr<int>
{
  auto p = std::make_shared<int>(1);
  return p;
}

auto t43(std::weak_ptr<int> w) -> int
{
  auto p = w.lock();
  return p ? *p : 0;
}
