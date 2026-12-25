#include <auxid/validator.hpp>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>
// A unique_ptr may only be followed where it is known to own something. libc++ never checks that.
AU_PROFILE(strict);

struct Node
{
  int v = 0;
  std::unique_ptr<Node> next; // expect: recursion
};

struct B
{
  virtual ~B() = default;
  int x = 1;
};

struct D : B
{
};

auto cond() -> bool;

namespace full
{
  auto a(const std::unique_ptr<int> &p) -> int
  {
    if (p)
      return *p;
    return 0;
  }

  auto b(const std::unique_ptr<int> &p) -> int
  {
    if (!p)
      return 0;
    return *p;
  }

  auto c(const std::unique_ptr<int> &p) -> int
  {
    if (p == nullptr)
      return 0;
    return *p;
  }

  auto d(const std::unique_ptr<int> &p) -> int
  {
    return p != nullptr ? *p : 0;
  }

  auto e(const std::unique_ptr<int> &p, const std::unique_ptr<int> &q) -> bool
  {
    return p && q && *p == *q;
  }

  auto f(const std::unique_ptr<int> &p) -> bool
  {
    return !p || *p == 1;
  }

  auto g() -> int
  {
    auto p = std::make_unique<int>(1);
    *p = 2;
    auto q = std::move(p);
    return *q + *std::make_unique<int>(3);
  }

  auto h(std::unique_ptr<Node> n) -> int
  {
    int s = 0;
    while (n)
    {
      s += n->v;
      auto r = std::move(n->next);
      n = std::move(r);
    }
    return s;
  }

  auto i(std::unique_ptr<Node> &n) -> void
  {
    if (n)
    {
      n->v = 1;
      n->next = std::make_unique<Node>();
      n->next.reset();
      n->v = 2;
    }
  }

  auto j(const Node &n) -> int
  {
    if (n.next)
      return n.next->v;
    return 0;
  }

  auto k(const std::vector<std::unique_ptr<int>> &v) -> int
  {
    int s = 0;
    for (const auto &p : v)
      if (p)
        s += *p;
    const auto &x = v[0];
    return x ? s + *x : s;
  }

  auto l(const std::unique_ptr<int> &p) -> int
  {
    if (nullptr != p)
      return *p;
    return 0;
  }

  auto m() -> int
  {
    std::unique_ptr<B> b = std::make_unique<D>();
    std::unique_ptr<B> c;
    c = std::make_unique<D>();
    return b->x + c->x;
  }

  auto n(std::string s) -> std::optional<std::string>
  {
    std::optional<std::string> o;
    o = std::move(s);
    return o;
  }

  auto o(bool x) -> int
  {
    auto p = x ? std::make_unique<int>(1) : std::make_unique<int>(2);
    return *p;
  }

  auto q(bool x) -> int
  {
    std::unique_ptr<int> p;
    if (x)
      p = std::make_unique<int>(1);
    else
      p = std::make_unique<int>(2);
    return *p;
  }

  auto r(std::unique_ptr<int> p) -> int
  {
    int s = 0;
    for (int i = 0; p && i < *p; ++i)
      s += *p;
    do
    {
      if (!p)
        break;
      s += *p;
    } while (*p > 3);
    return s;
  }

  auto w() -> int
  {
    if (auto p = std::make_unique<int>(1); p)
      return *p;
    if (const auto p = std::make_unique<int>(4))
      return *p;
    return 0;
  }

  class K
  {
    std::unique_ptr<int> m;

public:
    K() : m(std::make_unique<int>(1))
    {
      *m = 2;
    }

    auto get() const -> int
    {
      return m ? *m : 0;
    }

    auto set() -> void
    {
      if (!m)
        m = std::make_unique<int>(3);
      *m = 4;
    }
  };

  auto good1(std::unique_ptr<int> p, bool x) -> int
  {
    if (!(p && x))
      return 0;
    return *p;
  }

  auto good2(std::unique_ptr<int> p, std::unique_ptr<int> q) -> int
  {
    if (!p)
      return 0;
    q = std::move(p);
    return *q;
  }

  auto good3(std::unique_ptr<Node> n) -> int
  {
    if (n)
      if (auto &r = n->next; r)
      {
        r->v = 2;
        r->next.reset();
        return r->v;
      }
    return 0;
  }
} // namespace full

namespace maybe_empty
{
  auto a(const std::unique_ptr<int> &p) -> int
  {
    return *p; // expect: maybe-empty
  }

  auto b(const std::unique_ptr<int> &p) -> int
  {
    if (!p)
      return *p; // expect: maybe-empty
    return 0;
  }

  auto c(const std::unique_ptr<int> &p) -> int
  {
    if (p == nullptr)
      return *p; // expect: maybe-empty
    return 1;
  }

  auto d(const std::unique_ptr<int> &p) -> int
  {
    return p != nullptr ? 0 : *p; // expect: maybe-empty
  }

  auto e(const std::unique_ptr<int> &p, const std::unique_ptr<int> &q) -> bool
  {
    return (p || q) && *p == 1; // expect: maybe-empty
  }

  auto f(const std::unique_ptr<int> &p, bool x) -> int
  {
    if (p || x)
      return *p; // expect: maybe-empty
    return 0;
  }

  auto g(std::unique_ptr<int> p) -> int
  {
    if (p)
    {
      p.reset();
      return *p; // expect: maybe-empty
    }
    return 0;
  }

  auto h(std::unique_ptr<int> p) -> int
  {
    if (p)
    {
      p = nullptr;
      return *p; // expect: maybe-empty
    }
    return 0;
  }

  auto clear(std::unique_ptr<int> &p) -> bool
  {
    p.reset();
    return true;
  }

  auto i(std::unique_ptr<int> p) -> int
  {
    if (p && clear(p))
      return *p; // expect: maybe-empty
    return 0;
  }

  auto j(std::unique_ptr<int> p) -> int
  {
    if (!p)
      return 0;
    int s = 0;
    for (int i = 0; i < 2; ++i)
    {
      s += *p; // expect: maybe-empty
      clear(p);
    }
    return s;
  }

  auto k(std::unique_ptr<int> p) -> int
  {
    while (p)
    {
      clear(p);
    }
    return *p; // expect: maybe-empty
  }

  auto l(Node &n) -> int
  {
    if (n.next)
    {
      n = Node{};
      return n.next->v; // expect: maybe-empty
    }
    return 0;
  }

  auto m(Node &n) -> int
  {
    if (n.next)
    {
      auto f = [&n] { n.next.reset(); };
      f();
      return n.next->v; // expect: maybe-empty
    }
    return 0;
  }

  auto n(const std::vector<std::unique_ptr<int>> &v) -> int
  {
    if (v[0])
      return *v[0]; // expect: maybe-empty
    return 0;
  }

  auto o(bool x) -> int
  {
    std::unique_ptr<int> p;
    if (x)
      p = std::make_unique<int>(1);
    return *p; // expect: maybe-empty
  }

  auto q(bool x) -> int
  {
    auto p = x ? std::make_unique<int>(1) : std::unique_ptr<int>();
    return *p; // expect: maybe-empty
  }

  auto r(std::unique_ptr<int> p, std::unique_ptr<int> q) -> int
  {
    if (p)
      return *q; // expect: maybe-empty
    return 0;
  }

  auto s(std::unique_ptr<int> p, int k) -> int
  {
    if (!p)
      return 0;
    switch (k)
    {
    case 1:
      p = nullptr;
      break;
    default:
      break;
    }
    return *p; // expect: maybe-empty
  }

  auto t(std::unique_ptr<Node> n) -> int
  {
    if (n)
    {
      return n->next->v; // expect: maybe-empty
    }
    return 0;
  }

  auto u(std::unique_ptr<int> p) -> int
  {
    if (!p)
      return 0;
    auto &q = p;
    q.reset();
    return *p; // expect: maybe-empty
  }

  auto v(std::unique_ptr<int> p) -> int
  {
    if (!p)
      return 0;
    auto q = [p = std::move(p)] { return *p; }; // expect: maybe-empty
    return q();
  }

  auto w(std::unique_ptr<int> p) -> int
  {
    int s = 0;
    do
    {
      s += *p; // expect: maybe-empty
    } while (p);
    return s;
  }

  class K
  {
    std::unique_ptr<int> m;

    auto drop() -> void
    {
      m.reset();
    }

public:
    K() : m(std::make_unique<int>(1))
    {
    }

    auto x() const -> int
    {
      return *m; // expect: maybe-empty
    }

    auto y() -> int
    {
      if (!m)
        return 0;
      drop();
      return *m; // expect: maybe-empty
    }
  };

  auto x(std::unique_ptr<int> p) -> int
  {
    if (!p)
      return 0;
    AU_TRUSTED("test")
    {
      p.reset();
    }
    return *p; // expect: maybe-empty
  }

  auto y() -> int
  {
    std::unique_ptr<int> p;
    return *p; // expect: maybe-empty
  }
} // namespace maybe_empty

namespace sneaky
{
  auto a(std::unique_ptr<int> p) -> int
  {
    auto f = [&p] { p.reset(); };
    if (p)
    {
      f(); // expect: invalidated-borrow
      return *p;
    }
    return 0;
  }

  auto b(std::unique_ptr<int> p) -> int
  {
    if (p && (p.reset(), true) && *p == 1) // expect: maybe-empty
      return 1;
    return 0;
  }

  auto c(std::unique_ptr<int> p) -> int
  {
    const auto &r = p;
    if (r)
    {
      p.reset();
      return *r; // expect: invalidated-borrow
    }
    return 0;
  }

  class O
  {
    std::unique_ptr<int> p;

public:
    auto ref() -> std::unique_ptr<int> &
    {
      return p;
    }

    auto f() -> int
    {
      if (p)
      {
        ref() = nullptr;
        return *p; // expect: maybe-empty
      }
      return 0;
    }
  };

  auto d(Node &n) -> int
  {
    auto &p = n.next;
    if (p)
    {
      n.next.reset();
      return p->v; // expect: invalidated-borrow
    }
    return 0;
  }

  auto e(std::unique_ptr<int> p, std::unique_ptr<int> q) -> int
  {
    if (p)
    {
      p = std::move(q);
      return *p; // expect: maybe-empty
    }
    return 0;
  }

  auto f(Node &n, Node m) -> int
  {
    if (n.next)
    {
      n = std::move(m);
      return n.next->v; // expect: maybe-empty
    }
    return 0;
  }

  auto g(std::unique_ptr<Node> n) -> int
  {
    if (n && n->next)
    {
      auto t = std::move(n->next);
      n = std::move(t);
      return n->v; // expect: maybe-empty
    }
    return 0;
  }

  template<class F> auto call(const F &f) -> int
  {
    f();
    return 1;
  }

  auto h(std::unique_ptr<int> p) -> int
  {
    if (!p)
      return 0;
    return call([&p] { p.reset(); }) + *p; // expect: unsequenced expect: maybe-empty
  }

  auto i(std::unique_ptr<int> p, std::unique_ptr<int> q, bool x) -> int
  {
    if (!p || !q)
      return 0;
    auto &r = x ? p : q;
    r.reset();
    return *p; // expect: maybe-empty
  }

  auto j(std::unique_ptr<int> p) -> int
  {
    if (!p)
      return 0;
    for (int k = 0; k < 3; ++k)
    {
      if (k == 1)
      {
        p.reset();
        continue;
      }
      if (k == 2)
        return *p; // expect: maybe-empty
    }
    return 1;
  }

  auto k(std::unique_ptr<int> p, bool x) -> int
  {
    if (!(p && x))
      return *p; // expect: maybe-empty
    return 0;
  }

  auto l(std::unique_ptr<int> p, bool x) -> int
  {
    if (!p && x)
      return 0;
    return *p; // expect: maybe-empty
  }

  auto m(std::optional<std::unique_ptr<int>> o) -> int
  {
    if (*o)
      return **o; // expect: maybe-empty
    return 0;
  }

  auto n(std::unique_ptr<int> p) -> int
  {
    const bool ok = p != nullptr;
    p.reset();
    return ok ? *p : 0; // expect: maybe-empty
  }

  auto o(std::unique_ptr<int> p) -> int
  {
    std::vector<std::unique_ptr<int>> v;
    if (p)
    {
      v.push_back(std::move(p));
      p = std::unique_ptr<int>();
      return *p; // expect: maybe-empty
    }
    return 0;
  }
} // namespace sneaky
