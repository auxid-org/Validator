// AU_INVARIANT(m_p != nullptr): classes that break the promise, and code that would rely on it too early or too late.
#include <auxid/validator.hpp>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>
AU_PROFILE(strict);
using std::make_shared;
using std::make_unique;
using std::shared_ptr;
using std::unique_ptr;

struct I
{
  int n = 0;
};

class G
{
  unique_ptr<I> m_p;
  AU_INVARIANT(m_p != nullptr);

  public:
  G() : m_p(make_unique<I>())
  {
  }

  auto n() const -> int
  {
    return m_p->n;
  }

  auto set(int x) -> void
  {
    m_p->n = x;
  }

  auto renew() -> void
  {
    m_p = make_unique<I>();
  }
};

class Sh
{
  shared_ptr<I> m_p = make_shared<I>();
  AU_INVARIANT(m_p);

  public:
  auto n() const -> int
  {
    return m_p->n;
  }
};

template<typename T> class Tm
{
  unique_ptr<T> m_p = make_unique<T>();
  int k = 0;
  AU_INVARIANT(m_p != nullptr);

  public:
  auto get() const -> const T &
  {
    return *m_p;
  }
};

class Pub
{
  public:
  Pub() : p(make_unique<I>())
  {
  }

  unique_ptr<I> p;
  AU_INVARIANT(p != nullptr);
};

class C1
{
  unique_ptr<I> m_p;
  AU_INVARIANT(m_p != nullptr);

  public:
  C1()
  {
  }
};

class C2
{
  unique_ptr<I> m_p;
  AU_INVARIANT(m_p != nullptr);
  int k = 0;
};

class C3
{
  unique_ptr<I> m_p;
  AU_INVARIANT(m_p != nullptr);

  public:
  explicit C3(unique_ptr<I> p) : m_p(std::move(p))
  {
  }
};

class C4
{
  unique_ptr<I> m_p;
  AU_INVARIANT(m_p != nullptr);

  public:
  C4() : m_p(make_unique<I>())
  {
    m_p.reset();
  }
};

class C5
{
  unique_ptr<I> m_p;
  AU_INVARIANT(m_p != nullptr);

  public:
  C5() : m_p(make_unique<I>())
  {
  }

  auto a() -> void
  {
    m_p = nullptr;
  }
};

class C6
{
  unique_ptr<I> m_p;
  AU_INVARIANT(m_p != nullptr);

  public:
  C6() : m_p(make_unique<I>())
  {
  }

  auto a() -> unique_ptr<I>
  {
    return std::move(m_p);
  }
};

class C7
{
  unique_ptr<I> m_p;
  AU_INVARIANT(m_p != nullptr);

  public:
  C7() : m_p(make_unique<I>())
  {
  }

  auto a() -> unique_ptr<I>
  {
    return std::exchange(m_p, nullptr);
  }
};

class C8
{
  unique_ptr<I> m_p;
  AU_INVARIANT(m_p != nullptr);

  public:
  C8() : m_p(make_unique<I>())
  {
  }

  auto a(unique_ptr<I> &o) -> void
  {
    std::swap(m_p, o);
  }
};

class C9
{
  unique_ptr<I> m_p;
  AU_INVARIANT(m_p != nullptr);

  public:
  C9() : m_p(make_unique<I>())
  {
  }

  auto a() -> unique_ptr<I> &
  {
    return m_p;
  }
};

class D1
{
  unique_ptr<I> m_p;
  AU_INVARIANT(m_p != nullptr);

  public:
  D1() : m_p(make_unique<I>())
  {
  }

  auto a() -> void
  {
    auto &q = m_p;
    q.reset();
  }
};

class D2
{
  unique_ptr<I> m_p;
  AU_INVARIANT(m_p != nullptr);

  public:
  D2() : m_p(make_unique<I>())
  {
  }

  auto a() -> void
  {
    auto f = [this] { m_p.reset(); };
    f();
  }
};

class D3
{
  unique_ptr<I> m_p;
  AU_INVARIANT(m_p != nullptr);

  public:
  D3() : m_p(make_unique<I>())
  {
  }

  D3(D3 &&) = default;

  ~D3()
  {
    m_p->n = 1;
  }
};

class D4
{
  unique_ptr<I> m_p;
  AU_INVARIANT(m_p != nullptr);

  auto close() -> void
  {
    m_p->n = 1;
  }

  public:
  D4() : m_p(make_unique<I>())
  {
  }

  D4(D4 &&) = default;

  ~D4()
  {
    close();
  }
};

class D5
{
  G g;

  public:
  D5()
  {
  }

  D5(D5 &&) = default;

  ~D5()
  {
    g.set(1);
  }
};

class D6
{
  G g;

  auto close() -> void
  {
    g.set(2);
  }

  public:
  D6()
  {
  }

  D6(D6 &&) = default;

  ~D6()
  {
    close();
  }
};

class D7
{
  unique_ptr<I> m_p;
  AU_INVARIANT(m_p != nullptr);

  public:
  D7() : m_p(make_unique<I>())
  {
  }

  D7(D7 &&) = default;

  auto operator=(D7 &&o) -> D7 &
  {
    m_p->n = o.m_p->n;
    return *this;
  }
};

class D8
{
  unique_ptr<I> m_p;
  AU_INVARIANT(m_p != nullptr);

  public:
  D8() : m_p(make_unique<I>())
  {
  }

  D8(D8 &&) = default;

  auto operator=(D8 &&o) -> D8 &
  {
    m_p = std::move(o.m_p);
    return *this;
  }
};

class D9
{
  unique_ptr<I> m_p;
  AU_INVARIANT(m_p != nullptr);

  public:
  D9() : m_p(make_unique<I>())
  {
  }

  D9(D9 &&) = default;

  auto operator=(D9 &&o) -> void
  {
  }
};

class E1
{
  G g;

  public:
  E1()
  {
  }

  E1(E1 &&) = default;

  ~E1()
  {
    auto &h = g;
    h.set(1);
  }
};

class E2
{
  std::optional<G> g;

  public:
  E2()
  {
  }

  E2(E2 &&) = default;

  ~E2()
  {
    if (g)
      g->set(1);
  }
};

class E3
{
  unique_ptr<I> m_p;
  AU_INVARIANT(m_p != nullptr);

  public:
  E3() : m_p(make_unique<I>())
  {
  }

  E3(E3 &&) = default;

  ~E3()
  {
    if (m_p)
      m_p->n = 1;
  }
};

class E4
{
  unique_ptr<I> m_p;
  AU_INVARIANT(m_p != nullptr);

  public:
  E4() : m_p(make_unique<I>())
  {
  }

  E4(E4 &&) = default;

  ~E4()
  {
    auto f = [this] { m_p->n = 1; };
    f();
  }
};

class E5
{
  unique_ptr<I> m_p;
  AU_INVARIANT(m_p != nullptr);

  public:
  E5() : m_p(make_unique<I>())
  {
  }

  E5(const E5 &o) : m_p(make_unique<I>(*o.m_p))
  {
  }
};

class E6
{
  unique_ptr<I> m_p;
  AU_INVARIANT(m_p == nullptr);

  public:
  E6()
  {
  }

  auto a() const -> int
  {
    return m_p->n;
  }
};

class E7
{
  unique_ptr<I> m_p;
  int k = 0;
  AU_INVARIANT(k == 0 || m_p != nullptr);

  public:
  E7()
  {
  }

  auto a() const -> int
  {
    return m_p->n;
  }
};

class E8
{
  unique_ptr<I> m_p;
  int k = 0;
  AU_INVARIANT(k == 0 && m_p != nullptr);

  public:
  E8() : m_p(make_unique<I>())
  {
  }

  auto a() const -> int
  {
    return m_p->n;
  }
};

class E9 : public G
{
  public:
  auto a() const -> int
  {
    return n();
  }
};

class F1
{
  unique_ptr<I> m_p;
  int k;
  AU_INVARIANT(m_p != nullptr);

  public:
  F1() : m_p(make_unique<I>()), k(m_p->n)
  {
  }
};

class F2
{
  unique_ptr<I> m_p;
  AU_INVARIANT(m_p != nullptr);

  public:
  F2(int) : m_p(make_unique<I>())
  {
  }

  F2() : F2(1)
  {
  }
};

struct F3
{
  unique_ptr<I> p;
  AU_INVARIANT(p != nullptr);
};

auto t01() -> int
{
  G g;
  g.set(2);
  g.renew();
  return g.n();
}

auto t02() -> int
{
  G g;
  G h = std::move(g);
  return g.n();
}

auto t03() -> int
{
  G g;
  G h = std::move(g);
  g = G();
  return g.n();
}

auto t04() -> int
{
  const Sh a;
  const Sh b = a;
  return a.n() + b.n();
}

auto t05() -> int
{
  const Tm<int> a;
  return a.get();
}

auto t06() -> int
{
  Pub a;
  a.p.reset();
  return a.p->n;
}

auto t07() -> int
{
  Pub a;
  auto q = std::move(a.p);
  return a.p->n;
}

auto t08() -> int
{
  Pub a;
  return a.p->n;
}

auto t09() -> int
{
  Pub a;
  auto &[q] = a;
  q.reset();
  return a.p->n;
}

auto t10() -> int
{
  Pub a;
  auto &b = a;
  b.p = nullptr;
  return a.p->n;
}

auto t11() -> int
{
  std::vector<Pub> v;
  v.push_back(Pub());
  v[0].p = nullptr;
  return v[0].p->n;
}

auto t12(std::vector<Pub> &v) -> int
{
  int n = 0;
  for (auto &x : v)
    n += x.p->n;
  return n;
}

auto t13(std::vector<Pub> &v) -> void
{
  for (auto &x : v)
    x.p.reset();
}

auto t14(Pub &a) -> void
{
  a = Pub();
  a.p = make_unique<I>();
}

auto t15(Pub &a, unique_ptr<I> q) -> void
{
  if (q)
    a.p = std::move(q);
}

auto t16(Pub &a, unique_ptr<I> q) -> void
{
  a.p = std::move(q);
}

auto t17() -> int
{
  Pub a;
  auto &[q] = a;
  auto f = [&q] { q.reset(); };
  f();
  return a.p->n;
}

auto t18(shared_ptr<Pub> a) -> int
{
  return a ? a->p->n : 0;
}

auto t19(std::pair<G, int> &a) -> int
{
  G b = std::move(a.first);
  return a.first.n();
}

struct NC
{
  int n = 0;
  NC() = default;
  NC(const NC &) = delete;
  NC(NC &&) = default;
};

struct Dv : I
{
  int m = 0;
};

class F4
{
  unique_ptr<I> m_p;
  AU_INVARIANT(m_p != nullptr);

  public:
  F4() : m_p(make_unique<I>())
  {
  }

  F4(F4 &&) = default;

  auto operator=(const F4 &o) -> F4 &
  {
    if (this == &o)
      return *this;
    m_p = make_unique<I>(*o.m_p);
    return *this;
  }
};

class F5
{
  unique_ptr<I> m_p;
  AU_INVARIANT(m_p != nullptr);

  public:
  F5() : m_p(make_unique<I>())
  {
  }

  F5(F5 &&) = default;

  auto operator=(const F5 &o) -> F5 &
  {
    m_p = make_unique<I>(*o.m_p);
    return *this;
  }
};

auto t20(const I &i) -> int
{
  return make_unique<I>(i)->n;
}

auto t21(const I &i) -> int
{
  const auto p = make_unique<I>(i);
  return p->n;
}

auto t22() -> int
{
  NC i;
  const auto p = make_unique<NC>(std::move(i));
  return p->n + i.n;
}

auto t23(const Dv &i) -> int
{
  const auto p = make_shared<I>(i);
  return p->n;
}
