// Two more rounds of attacks: lambdas, classes, ranges, moves and trusted code. Every function has a real bug.
#include <auxid/validator.hpp>

#include "trusted.hpp"

#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>
#include <memory>
#include <algorithm>
AU_PROFILE(strict);

namespace closures
{
  // 1 lambda in a vector-like template struct, moved out of scope
  template<typename F> struct Holder
  {
    F f;
  };

  auto a1() -> int
  {
    std::vector<int> v = {1};
    Holder h{[&v] { v.push_back(1); }};
    const int &r = v[0];
    h.f(); // expect: invalidated-borrow
    return r;
  }

  // 2 generic lambda storing
  auto b1() -> std::size_t
  {
    std::string_view out;
    {
      const std::string s = "x";
      auto g = [&out](const auto &t) { out = t; };
      g(s);
    }
    return out.size(); // expect: dangling-borrow
  }

  // 3 lambda capturing this, object dies
  struct Obj
  {
    std::string s;

    auto get() const
    {
      return [this]() -> const std::string & { return s; };
    }
  };

  auto c1() -> std::size_t
  {
    const Obj *p = nullptr;
    std::optional<int> k;
    const auto f = Obj().get();
    return f().size(); // expect: dangling-borrow
  }

  // 4 this-capturing mutator while borrowed
  struct Obj2
  {
    std::vector<int> v;

    auto bad() -> int
    {
      v.push_back(1);
      const int &r = v[0];
      auto f = [this] { v.push_back(1); };
      f();
      return r; // expect: invalidated-borrow
    }
  };

  // 5 init capture by reference
  auto d1() -> int
  {
    std::vector<int> v = {1};
    const int &r = v[0];
    auto f = [&w = v] { w.push_back(2); };
    f();
    return r; // expect: invalidated-borrow
  }

  // 6 nested lambda mutation
  auto e1() -> int
  {
    std::vector<int> v = {1};
    const int &r = v[0];
    auto f = [&v] {
      auto g = [&v] { v.push_back(2); };
      g();
    };
    f();
    return r; // expect: invalidated-borrow
  }

  // 7 mutable lambda own copy returned by ref
  auto f1() -> int
  {
    const int *p = nullptr;
    {
      auto f = [x = 3]() mutable -> int & { return ++x; };
      p = &f();
    }
    return p == nullptr; // expect: dangling-borrow
  }

  // 8 lambda passed by const ref that mutates
  template<typename F> auto run(const F &f) -> void
  {
    f();
  }

  auto g1() -> int
  {
    std::vector<int> v = {1};
    const int &r = v[0];
    run([&v] { v.push_back(2); });
    return r; // expect: invalidated-borrow
  }

  // 9 array of views
  auto h1() -> std::size_t
  {
    std::string_view a[2] = {"a", "b"};
    {
      const std::string s = "x";
      a[1] = s;
    }
    return a[0].size(); // expect: dangling-borrow
  }

  // 10 uninitialised array
  auto i1() -> int
  {
    int a[2]; // expect: uninitialized
    return a[0];
  }

  // 11 own range, mutated in the loop
  struct Bag
  {
    std::vector<int> v;

    auto begin() const -> const int *
    {
      return v.data();
    }

    auto end() const -> const int *
    {
      AU_TRUSTED("one past the last element that begin() starts") return v.data() + v.size();
    }

    auto add() -> void
    {
      v.push_back(1);
    }
  };

  auto j1() -> int
  {
    Bag b;
    int n = 0;
    for (const int &x : b) // expect: invalidated-borrow
    {
      b.add();
      n += x;
    }
    return n;
  }

  // 12 range over a temporary's inside
  struct Own
  {
    Bag b;

    auto bag() -> Bag &
    {
      return b;
    }
  };

  auto k1() -> int
  {
    int n = 0;
    for (const int &x : Own().bag()) // expect: dangling-borrow
      n += x;
    return n;
  }

  // 13 delegating constructor borrows local
  struct AU_LIFETIME(a) Ref
  {
    const std::string &AU_IN(a) s;

    Ref(const std::string &AU_IN(a) t) : s(t)
    {
    }

    Ref() : Ref(std::string("tmp"))
    {
    } // expect: dangling-borrow
  };

  // 14 const lambda recursion through as_const
  auto l1() -> int
  {
    std::vector<int> v = {1};
    auto f = [&v] { v.push_back(2); };
    const int &r = v[0];
    std::as_const(f)(); // expect: invalidated-borrow
    return r;
  }

  // 15 optional of lambda
  auto m1() -> int
  {
    std::vector<int> v = {1};
    std::optional o{[&v] { v.push_back(2); }};
    const int &r = v[0];
    (*o)(); // expect: invalidated-borrow
    return r;
  }

  // 16 max with temporary
  auto n1(const std::string &s) -> std::size_t
  {
    const std::string &r = std::max(s, std::string("tmp"));
    return r.size(); // expect: dangling-borrow
  }

  // 17 raw pointer to void to const
  auto o1() -> bool
  {
    const void *p = nullptr;
    {
      int x = 1;
      p = &x;
    }
    return p == nullptr; // expect: dangling-borrow
  }

  // 18 slice through base ref keeps
  struct B
  {
    std::string s;
  };

  struct D : B
  {
    std::string t;
  };

  auto p1() -> std::size_t
  {
    const std::string *q = nullptr;
    {
      D d;
      B &b = d;
      q = &b.s;
    }
    return q == nullptr; // expect: dangling-borrow
  }

  // 19 assign base part, derived borrow
  auto q1() -> std::size_t
  {
    D d;
    const std::string_view v = d.s;
    B &b = d;
    b = B();
    return v.size(); // expect: invalidated-borrow
  }

  // 20 lambda param returned
  auto r1() -> std::size_t
  {
    const auto id = [](const std::string &x) -> const std::string & { return x; };
    const std::string &r = id(std::string("t"));
    return r.size(); // expect: dangling-borrow
  }

  // 21 trusted allocator / forward double
  template<typename T> auto fwd(T &&t) -> std::size_t
  {
    const std::string a = std::forward<T>(t);
    return t.size() + a.size(); // expect: use-after-move
  }

  auto s1() -> std::size_t
  {
    return fwd(std::string("x"));
  }

  // 22 recursion: mutable lambda captured by another lambda, copied
  auto t1() -> int
  {
    int n = 0;
    auto f = [&n] { ++n; };
    auto g = [f] { f(); }; // expect: copied-lambda
    g();
    f();
    return n;
  }

  // 23 lambda's captured view outlives
  auto u1() -> std::size_t
  {
    std::string_view o;
    {
      std::string s = "x";
      auto f = [v = std::string_view(s)] { return v; };
      o = f();
    }
    return o.size(); // expect: dangling-borrow
  }

  // 24 unique_ptr lambda
  auto v1() -> int
  {
    auto p = std::make_unique<int>(1);
    auto take = [q = std::move(p)] { return q ? *q : 0; };
    return take() + *p; // expect: use-after-move expect: maybe-empty
  }
} // namespace closures

namespace objects
{
  struct Two
  {
    std::string a;
    std::string b;
  };

  auto a1() -> std::size_t
  {
    Two t;
    std::size_t n = 0;
    for (int i = 0; i < 2; ++i)
    {
      const std::string s = std::move(t.a); // expect: use-after-move
      n += s.size();
    }
    return n;
  }

  auto a2(bool k) -> std::size_t
  {
    Two t;
    if (k)
    {
      const std::string s = std::move(t.a);
    }
    return t.a.size(); // expect: use-after-move
  }

  auto a3() -> int
  {
    std::vector<int> v = {1};
    auto f = [&v] { v.push_back(1); };
    const int *r = &v[0];
    for (int i = 0; i < 2; ++i)
    {
      f(); // expect: invalidated-borrow
    }
    return r == nullptr;
  }

  auto a4() -> std::size_t
  {
    std::string_view o;
    for (int i = 0; i < 2; ++i)
    {
      const std::string s = "x";
      const auto f = [&o, &s] { o = s; }; // expect: dangling-borrow
      f();
    }
    return o.size();
  }

  auto a5() -> std::size_t
  {
    std::string_view o;
    {
      const std::string s = "x";
      AU_TRUSTED("test") const std::string_view v = s;
      o = v;
    }
    return o.size(); // expect: dangling-borrow
  }

  auto a6() -> int
  {
    std::vector<int> v = {1};
    AU_TRUSTED("test") int &r = v[0];
    v.push_back(2);
    return r; // expect: invalidated-borrow
  }

  auto a7(int &x) -> void
  {
    trusted::write_to(&x); // expect: raw-pointer
  }

  auto a8(const trusted::Base &b) -> const trusted::Derived &
  {
    return static_cast<const trusted::Derived &>(b); // expect: banned
  }

  auto a9() -> int
  {
    int a[2][2] = {{1, 2}, {3, 4}};
    return a[1][2]; // expect: bounds
  }

  auto b1() -> std::size_t
  {
    std::unique_ptr<trusted::Base> p = std::make_unique<trusted::Derived>();
    const trusted::Base &r = *p;
    p.reset();
    return static_cast<std::size_t>(r.n); // expect: invalidated-borrow
  }

  auto b2(const std::string &s) -> std::size_t
  {
    const std::string *p = &s;
    {
      const std::string t = "x";
      p = p == nullptr ? &s : &t;
    }
    return p == nullptr; // expect: dangling-borrow
  }

  struct AU_LIFETIME(a) It
  {
    const int &AU_IN(a) x;

    auto operator*() const -> const int &AU_IN(a)
    {
      return x;
    }
  };

  auto b3() -> int
  {
    const int *p = nullptr;
    {
      const int n = 1;
      const It it{n};
      p = &*it;
    }
    return p == nullptr; // expect: dangling-borrow
  }

  auto b4() -> std::size_t
  {
    std::vector<std::string> v;
    v.push_back("x");
    for (const auto &s : v) // expect: invalidated-borrow
    {
      [&v] { v.clear(); }();
      if (s.empty())
        return 1;
    }
    return 0;
  }

  template<typename F> struct Later
  {
    F f;

    explicit Later(F g) : f(std::move(g))
    {
    }

    auto run() const -> void
    {
      f();
    }
  };

  auto b5() -> int
  {
    std::vector<int> v = {1};
    const Later l([&v] { v.push_back(1); });
    const int &r = v[0];
    l.run(); // expect: invalidated-borrow
    return r;
  }

  auto b6() -> int
  {
    std::vector<int> v = {1};
    const Later l([&v] { v.push_back(1); });
    const Later m = l; // expect: copied-lambda
    m.run();
    return v[0];
  }

  auto b7(std::string s) // expect: missing-lifetime
  {
    return [&s] { return s.size(); };
  }

  auto b8() -> std::size_t
  {
    auto f = [s = std::string("x")]() -> std::string_view { return s; };
    auto v = f();
    auto g = std::move(f);
    return v.size() + g().size(); // expect: invalidated-borrow
  }

  auto b9(const std::vector<std::string> &v) -> std::string
  {
    return std::move(v[0]); // expect: move-from-borrow
  }

  auto c1() -> int
  {
    int x = 1;
    int *p = &x;
    const int &r = x;
    trusted::write_to(p); // expect: invalidated-borrow expect: raw-pointer
    return r;
  }

  auto c2(std::span<int> s) -> int
  {
    return s[0];
  }

  auto c3() -> std::size_t
  {
    std::string s = "x";
    auto f = [&s](std::string &t) {
      t = "y";
      return s.size();
    };
    return f(s); // expect: conflicting-borrow
  }

  auto c4() -> std::size_t
  {
    const std::string &r = trusted::Pick().pick(std::string("a"));
    return r.size(); // expect: dangling-borrow
  }
} // namespace objects

// A lambda with nothing but a trusted block may change whatever it captured.
auto only_trusted() -> int
{
  int n = 1;
  const auto f = [&n] {
    AU_TRUSTED("sets n")
    {
      n = 3;
    }
  };
  const int &old = n;
  f(); // expect: invalidated-borrow
  return old;
}
