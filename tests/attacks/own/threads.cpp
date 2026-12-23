// Ways to get something past AU_SEND and AU_SYNC.
#include <auxid/validator.hpp>
AU_PROFILE(strict);
#include <functional>
#include <future>
#include <memory>
#include <optional>
#include <string>
#include <thread>
#include <utility>
#include <vector>

template <typename F>
AU_TRUSTED("the thread owns f, and is joined") auto go(AU_NEEDS_SEND F AU_IN(static) &&f) -> void
{
  std::thread(std::forward<F>(f)).join();
}

template <typename F>
AU_TRUSTED("both are joined") auto twice(AU_NEEDS_SYNC const F &f) -> void
{
  std::thread a(std::cref(f));
  std::thread b(std::cref(f));
  a.join();
  b.join();
}

class AU_TRUSTED("owns the count") Rc
{
  long *m_count;

public:
  AU_TRUSTED("makes it") Rc() : m_count(new long(1)) {}
  AU_TRUSTED("adds one") Rc(const Rc &o) : m_count(o.m_count) { ++*m_count; }
  auto operator=(const Rc &) -> Rc & = delete;
};

// A base class, an array, a pair, a nested lambda, an alias, a cast to a type that says less.
struct Derived : Rc
{
};
using Alias = Rc;
template <typename T> using Same = T;

auto inside(const Rc &rc) -> void
{
  go([d = Derived()]() -> void { static_cast<void>(d); });
  go([p = std::pair<int, Rc>(1, rc)]() -> void { static_cast<void>(p); });
  go([p = std::make_unique<Rc>(rc)]() -> void { static_cast<void>(p); });
  go([a = Same<Alias>(rc)]() -> void { static_cast<void>(a); });
  const Rc many[2] = {rc, rc};
  go([many]() -> void { static_cast<void>(many); });
  go([o = std::optional<Rc>(rc)]() mutable -> void { o.reset(); });
}

// Copying what a lambda refers to.
auto reads_twice() -> void
{
  int n = 0;
  const auto add = [&n]() -> void { n = n + 1; };
  twice(add);
}

// The library's own ways to start a thread, and its own shared owners.
auto library() -> void
{
  const Rc rc;
  std::thread t([rc]() -> void {});
  t.join();
  static_cast<void>(std::async([rc]() -> void {}));
  const std::shared_ptr<int> p = std::make_shared<int>(1);
  go([p]() -> void { static_cast<void>(p); });
  const std::function<void()> f = [rc]() -> void {};
  go(f);
}

// A mark on a class only speaks for the class, not for what it derives from or holds later.
template <typename T> class AU_SEND("sends its value", send) Box
{
  T m_value;

public:
  explicit Box(T v) : m_value(std::move(v)) {}
};

struct Loose : Box<int>
{
  Rc rc;
  Loose() : Box<int>(1) {}
};

auto marks(const Rc &rc) -> void
{
  go([b = Box<Box<Rc>>(Box<Rc>(rc))]() -> void { static_cast<void>(b); });
  go([l = Loose()]() -> void { static_cast<void>(l); });
  twice([b = Box<int>(1)]() -> void { static_cast<void>(b); });
}

// Trusted code out of sight: in a destructor, in a friend, in a member template, in an initial value.
struct InDestructor
{
  long n = 0;
  ~InDestructor()
  {
    AU_TRUSTED("x") static_cast<void>(n);
  }
};

struct InTemplate
{
  long n = 0;
  template <typename T> auto f(T) const -> void
  {
    AU_TRUSTED("x") const_cast<long &>(n)++;
  }
};

struct InFriend
{
  long n = 0;
  friend auto bump(const InFriend &f) -> void
  {
    AU_TRUSTED("x") const_cast<long &>(f.n)++;
  }
};

struct Outside
{
  long n = 0;
  auto f() const -> void;
};

auto hidden() -> void
{
  const InDestructor a;
  const InTemplate b;
  const InFriend c;
  const Outside d;
  go([a]() -> void { static_cast<void>(a); });
  go([b]() -> void { b.f(1); });
  go([c]() -> void { bump(c); });
  go([d]() -> void { d.f(); });
}

auto Outside::f() const -> void
{
  AU_TRUSTED("x") const_cast<long &>(n)++;
}

// Calls that are not written as calls.
struct Runs
{
  template <typename F> AU_TRUSTED("joined") auto operator()(AU_NEEDS_SEND F AU_IN(static) f) const -> void
  {
    std::thread(std::move(f)).join();
  }
  template <typename F> AU_TRUSTED("joined") auto operator<<(AU_NEEDS_SEND F AU_IN(static) f) const -> void
  {
    std::thread(std::move(f)).join();
  }
};

struct Converts
{
  AU_TRUSTED("joined") Converts(AU_NEEDS_SEND const Rc &rc) { std::thread([rc] {}).join(); }
};

auto takes(const Converts &) -> void
{
}

auto implicit(const Rc &rc) -> void
{
  const Runs runs;
  runs([rc]() -> void { static_cast<void>(rc); });
  runs << [rc]() -> void { static_cast<void>(rc); };
  takes(rc);
  const auto starts = [](AU_NEEDS_SEND const Rc &r) -> void { static_cast<void>(r); };
  starts(rc);
  const auto generic = [](const auto &r) -> void { go([r]() -> void { static_cast<void>(r); }); };
  generic(rc);
}
