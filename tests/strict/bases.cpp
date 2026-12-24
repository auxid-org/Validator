// Base classes that hold borrows. A lifetime of the base is the lifetime of the same name in the derived class.
#include <auxid/validator.hpp>
#include <string>
#include <string_view>

AU_PROFILE(strict);

struct AU_LIFETIME(a) Text
{
  explicit Text(std::string_view AU_IN(a) t) : text(t)
  {
  }

  auto set(std::string_view AU_IN(a) t) -> void
  {
    text = t;
  }

  std::string_view AU_IN(a) text;
};

struct AU_LIFETIME(a) Text2
{
  std::string_view AU_IN(a) text;
};

struct AU_LIFETIME(a) Named : Text
{
  Named(std::string_view AU_IN(a) t, int k) : Text(t), n(k)
  {
  }

  auto get() const -> std::string_view AU_IN(a)
  {
    return text;
  }

  int n;
};

template<class U> struct Hold
{
  explicit Hold(U v) : value(v)
  {
  }

  U value;
};

template<class T> struct Wrap : Hold<T>
{
  explicit Wrap(T v) : Hold<T>(v)
  {
  }

  auto get() const -> T
  {
    return this->value;
  }
};

struct AU_LIFETIME(c) Fixed : Hold<std::string_view AU_IN(c)>
{
  explicit Fixed(std::string_view AU_IN(c) v) : Hold<std::string_view>(v)
  {
  }
};

struct Lost : Text // expect: missing-lifetime
{
  explicit Lost(std::string_view t);
};

// Right.
auto through_base(const std::string &AU_IN(a) s) -> std::string_view AU_IN(a)
{
  const Named n(s, 1);
  return n.get();
}

auto through_template(const std::string &AU_IN(a) s) -> std::string_view AU_IN(a)
{
  const Wrap<std::string_view> w(s);
  return w.get();
}

// Wrong.
auto changed() -> std::size_t
{
  std::string s = "abc";
  const Named n(s, 1);
  s = "x";
  return n.text.size(); // expect: invalidated-borrow
}

auto set_later() -> std::size_t
{
  const std::string o = "o";
  Named n(o, 1);
  {
    const std::string s = "abc";
    n.set(s);
  }
  return n.get().size(); // expect: dangling-borrow
}

auto in_template() -> std::size_t
{
  std::string s = "abc";
  const Wrap<std::string_view> w(s);
  s = "x";
  return w.get().size(); // expect: invalidated-borrow
}

struct AU_LIFETIME(a) Line : Text2
{
  int number = 0;
};

auto with_braces() -> std::size_t
{
  std::string s = "abc";
  const Line n{{s}, 1};
  s = "x";
  return n.text.size(); // expect: invalidated-borrow
}
