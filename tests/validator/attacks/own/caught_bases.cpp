// Base classes that hold borrows, used in every way that loses one of them.
#include <auxid/validator.hpp>
#include <memory>
#include <string>
#include <string_view>
#include <utility>
#include <vector>
AU_PROFILE(strict);
using Sv = std::string_view;

struct AU_LIFETIME(a) Text
{
  explicit Text(Sv AU_IN(a) t) : text(t)
  {
  }

  Sv AU_IN(a) text;

  auto get() const -> Sv AU_IN(a)
  {
    return text;
  }

  auto set(Sv AU_IN(a) t) -> void
  {
    text = t;
  }
};

struct AU_LIFETIME(a) Named : Text
{
  explicit Named(Sv AU_IN(a) t, int k) : Text(t), n(k)
  {
  }

  int n;

  auto both() const -> Sv AU_IN(a)
  {
    return text;
  }

  auto viaget() const -> Sv AU_IN(a)
  {
    return get();
  }
};

struct AU_LIFETIME(a) AU_LIFETIME(b) Pair2 : Text
{
  Pair2(Sv AU_IN(a) x, Sv AU_IN(b) y) : Text(x), other(y)
  {
  }

  Sv AU_IN(b) other;

  auto wrong() const -> Sv AU_IN(b)
  {
    return text;
  }

  auto t01() const -> Sv AU_IN(b)
  {
    return get();
  }
};

struct Lost : Text
{
  Lost(Sv t) : Text(t)
  {
  }
};

template<class U> struct Hold
{
  explicit Hold(U v) : value(v)
  {
  }

  U value;

  auto get() const -> U
  {
    return value;
  }
};

template<class U> struct Text2
{
  explicit Text2(U v) : item(v)
  {
  }

  U item;
};

template<class T> struct Wrap : Hold<T>
{
  explicit Wrap(T v) : Hold<T>(v)
  {
  }

  auto again() const -> T
  {
    return this->value;
  }

  auto got() const -> T
  {
    return this->get();
  }
};

struct AU_LIFETIME(c) Fixed : Hold<Sv AU_IN(c)>
{
  explicit Fixed(Sv AU_IN(c) v) : Hold<Sv>(v)
  {
  }

  auto t03() const -> Sv AU_IN(c)
  {
    return value;
  }
};

struct NoName : Hold<Sv>
{
  explicit NoName(Sv v) : Hold<Sv>(v)
  {
  }
};

auto t05(const std::string &AU_IN(a) s) -> Sv AU_IN(a)
{
  const Named n(s, 1);
  return n.text;
}

auto t06() -> std::size_t
{
  Sv v;
  {
    const std::string s = "abc";
    const Named n(s, 1);
    v = n.text;
  }
  return v.size();
}

auto t07() -> std::size_t
{
  Sv v;
  {
    const std::string s = "abc";
    const Named n(s, 1);
    v = n.get();
  }
  return v.size();
}

auto t08() -> std::size_t
{
  Sv v;
  {
    const std::string s = "abc";
    const Named n(s, 1);
    v = n.both();
  }
  return v.size();
}

auto t09() -> std::size_t
{
  const std::string o = "o";
  Named n(o, 1);
  {
    const std::string s = "abc";
    n.set(s);
  }
  return n.both().size();
}

auto t10() -> std::size_t
{
  const std::string o = "o";
  Named n(o, 1);
  {
    const std::string s = "abc";
    n.text = s;
  }
  return n.get().size();
}

auto t11() -> std::size_t
{
  const std::string o = "o";
  Named n(o, 1);
  {
    const std::string s = "abc";
    Text &t = n;
    t.set(s);
  }
  return n.get().size();
}

auto t12() -> std::size_t
{
  const std::string o = "o";
  Named n(o, 1);
  {
    const std::string s = "abc";
    static_cast<Text &>(n) = Text(s);
  }
  return n.get().size();
}

auto t13() -> std::size_t
{
  std::string s = "abc";
  const Named n(s, 1);
  const Text t = n;
  s = "x";
  return t.get().size();
}

auto t14() -> std::size_t
{
  std::string s = "abc";
  const Wrap<Sv> w(s);
  s = "x";
  return w.value.size();
}

auto t15() -> std::size_t
{
  std::string s = "abc";
  const Wrap<Sv> w(s);
  const Sv v = w.again();
  s = "x";
  return v.size();
}

auto t16() -> std::size_t
{
  std::string s = "abc";
  const Wrap<Sv> w(s);
  const Sv v = w.got();
  s = "x";
  return v.size();
}

auto t17() -> std::size_t
{
  std::string s = "abc";
  const Fixed w(s);
  const Sv v = w.get();
  s = "x";
  return v.size();
}

auto t18() -> std::size_t
{
  const std::string a = "a";
  Sv v;
  {
    const std::string b = "b";
    const Pair2 p(a, b);
    v = p.text;
  }
  return v.size();
}

auto t19() -> std::size_t
{
  const std::string a = "a";
  Sv v;
  {
    const std::string b = "b";
    const Pair2 p(a, b);
    v = p.other;
  }
  return v.size();
}

struct AU_LIFETIME(a) Deep : Named
{
  explicit Deep(Sv AU_IN(a) t) : Named(t, 2)
  {
  }

  auto all() const -> Sv AU_IN(a)
  {
    return text;
  }
};

auto t20() -> std::size_t
{
  std::string s = "abc";
  const Deep d(s);
  const Sv v = d.all();
  s = "x";
  return v.size();
}

auto t21() -> std::size_t
{
  std::string s = "abc";
  const Deep d(s);
  const Sv v = d.text;
  s = "x";
  return v.size();
}

auto t22() -> std::size_t
{
  std::string s = "abc";
  const Deep d(s);
  const Text &t = d;
  s = "x";
  return t.text.size();
}

struct AU_LIFETIME(a) Shape
{
  explicit Shape(Sv AU_IN(a) t) : name(t)
  {
  }

  Shape(const Shape &) = default;
  auto operator=(const Shape &) -> Shape & = default;
  virtual ~Shape() = default;

  virtual auto show() const -> Sv AU_IN(a)
  {
    return name;
  }

  Sv AU_IN(a) name;
};

struct AU_LIFETIME(a) Circle : Shape
{
  explicit Circle(Sv AU_IN(a) t) : Shape(t)
  {
  }

  auto show() const -> Sv AU_IN(a) override
  {
    return name;
  }
};

struct AU_LIFETIME(a) AU_LIFETIME(b) Two : Shape
{
  Two(Sv AU_IN(a) t, Sv AU_IN(b) u) : Shape(t), more(u)
  {
  }

  Sv AU_IN(b) more;
};

auto show(const Shape AU_IN(a) & s) -> Sv AU_IN(a)
{
  return s.show();
}

auto t23(const std::string &AU_IN(a) s) -> Sv AU_IN(a)
{
  const Circle c(s);
  return show(c);
}

auto t24() -> std::size_t
{
  std::string s = "abc";
  const Circle c(s);
  const Sv v = show(c);
  s = "x";
  return v.size();
}

auto t25() -> std::size_t
{
  const std::string s = "abc";
  const Two t(s, s);
  return show(t).size();
}

auto t26() -> std::size_t
{
  std::string s = "abc";
  const std::unique_ptr<Shape> p = std::make_unique<Circle>(s);
  s = "x";
  return p ? p->show().size() : 0;
}

auto t27() -> int
{
  std::string s = "abc";
  const Circle c(s);
  s = "x";
  return 0;
}

struct AU_LIFETIME(a) Two2 : Text, Hold<Sv AU_IN(a)>
{
  explicit Two2(Sv AU_IN(a) t, Sv AU_IN(a) u) : Text(t), Hold<Sv>(u)
  {
  }
};

auto t28() -> std::size_t
{
  std::string s = "abc";
  const std::string o = "o";
  const Two2 d(o, s);
  s = "x";
  return d.value.size();
}

auto mk(Sv AU_IN(a) s) -> Named AU_IN(a)
{
  return Named(s, 3);
}

auto t29() -> std::size_t
{
  const Named n = mk(std::string("long text that is on the heap"));
  return n.text.size();
}

auto t30() -> std::size_t
{
  std::vector<Named> v;
  {
    const std::string s = "abc";
    v.push_back(Named(s, 1));
  }
  return v.empty() ? 0 : v[0].text.size();
}

struct AU_LIFETIME(a) Agg : Text
{
  int k = 0;
};

auto t31(const std::string &s) -> std::size_t
{
  const Agg g{Text(s), 1};
  return g.text.size();
}

template<class... Ts> struct All : Ts...
{
  using Ts::operator()...;
};
template<class... Ts> All(Ts...) -> All<Ts...>;

auto t32(std::string s) -> std::size_t
{
  const All f{[&s](int) { return s.size(); }, [](char) { return std::size_t{1}; }};
  s = "x";
  return f(1);
}

struct AU_LIFETIME(a) Swap : Text
{
  using Text::Text;

  auto t33(Sv AU_IN(a) t) -> void
  {
    text = t;
    Text::set(t);
    this->text = t;
  }
};

struct AU_LIFETIME(a) AU_LIFETIME(b) Cross : Text
{
  Cross(Sv AU_IN(a) x, Sv AU_IN(b) y) : Text(y), z(x)
  {
  }

  Sv AU_IN(a) z;
};

struct AU_LIFETIME(a) AU_LIFETIME(b) Cross2 : Text
{
  Cross2(Sv AU_IN(a) x, Sv AU_IN(b) y) : Text(x), z(y)
  {
  }

  Sv AU_IN(b) z;

  auto t35(Sv AU_IN(b) q) -> void
  {
    text = q;
  }

  auto t36(Sv AU_IN(b) q) -> void
  {
    set(q);
  }
};

struct Fix : Hold<Sv AU_IN(static)>
{
  explicit Fix(Sv AU_IN(x) v) : Hold<Sv>(v)
  {
  }
};

struct Lit : Hold<Sv AU_IN(static)>
{
  Lit() : Hold<Sv>("lit")
  {
  }

  auto t38() const -> Sv AU_IN(static)
  {
    return value;
  }
};

template<class A, class B> struct Two3 : Hold<A>, Text2<B>
{
  Two3(A a, B b) : Hold<A>(a), Text2<B>(b)
  {
  }

  auto first() const -> A
  {
    return this->value;
  }

  auto second() const -> B
  {
    return this->item;
  }
};

auto t40() -> std::size_t
{
  const std::string a = "a";
  Sv v;
  {
    const std::string b = "b";
    const Two3<Sv, Sv> p(a, b);
    v = p.first();
  }
  return v.size();
}

auto t41() -> std::size_t
{
  const std::string a = "a";
  Sv v;
  {
    const std::string b = "b";
    const Two3<Sv, Sv> p(a, b);
    v = p.second();
  }
  return v.size();
}

auto t42() -> std::size_t
{
  const std::string a = "a";
  Sv v;
  {
    const std::string b = "b";
    const Two3<Sv, Sv> p(a, b);
    v = p.item;
  }
  return v.size();
}

template<class T> struct Mid : Hold<T>
{
  using Hold<T>::Hold;

  explicit Mid(T v, int) : Hold<T>(v)
  {
  }
};

template<class T> struct Low : Mid<T>
{
  explicit Low(T v) : Mid<T>(v, 1)
  {
  }

  auto t43(T q) -> void
  {
    this->value = q;
  }

  auto low() const -> T
  {
    return Hold<T>::value;
  }
};

auto t44() -> std::size_t
{
  std::string s = "abc";
  const Low<Sv> d(s);
  const Sv v = d.low();
  s = "x";
  return v.size();
}

auto t45() -> std::size_t
{
  const std::string o = "o";
  Low<Sv> d(o);
  {
    const std::string s = "abc";
    d.t43(s);
  }
  return d.low().size();
}

struct AU_LIFETIME(a) Drops : Text
{
  explicit Drops(Sv AU_IN(a) t) : Text(t)
  {
  }

  ~Drops()
  {
    n = text.size();
  }

  std::size_t n = 0;
};

auto t46() -> int
{
  std::unique_ptr<int> p;
  const std::string o = "o";
  Drops d(o);
  const std::string s = "abc";
  d.set(s);
  return 0;
}

auto t47(Named &n, Sv AU_IN(b) s) -> void
{
  n.set(s);
}

auto t48(Named AU_IN(b) & n, Sv AU_IN(b) s) -> void
{
  n.set(s);
}

auto t49() -> std::size_t
{
  std::string s = "abc";
  Named n(s, 1);
  const Named m = std::move(n);
  s = "x";
  return m.get().size();
}

auto t50() -> std::size_t
{
  std::string s = "abc";
  const Named n(s, 1);
  const auto f = [n] { return n.get().size(); };
  s = "x";
  return f();
}

struct Shape0
{
  Shape0() = default;
  Shape0(const Shape0 &) = default;
  auto operator=(const Shape0 &) -> Shape0 & = default;
  virtual ~Shape0() = default;

  virtual auto size() const -> std::size_t
  {
    return 0;
  }
};

struct AU_LIFETIME(a) Bad0 : Shape0
{
  explicit Bad0(Sv AU_IN(a) t) : v(t)
  {
  }

  Sv AU_IN(a) v;

  auto size() const -> std::size_t override
  {
    return v.size();
  }
};

auto t51() -> std::size_t
{
  const std::string s = "abc";
  const Bad0 b(s);
  const Shape0 &r = b;
  return r.size();
}

struct AU_LIFETIME(a) Mids : Shape
{
  explicit Mids(Sv AU_IN(a) t) : Shape(t)
  {
  }
};

struct AU_LIFETIME(a) AU_LIFETIME(b) Lows : Mids
{
  Lows(Sv AU_IN(a) t, Sv AU_IN(b) u) : Mids(t), w(u)
  {
  }

  Sv AU_IN(b) w;
};

auto t52() -> std::size_t
{
  const std::string s = "abc";
  const Lows b(s, s);
  const Shape &r = b;
  return r.show().size();
}

auto t53() -> std::size_t
{
  const std::string s = "abc";
  const Lows b(s, s);
  return b.show().size();
}
