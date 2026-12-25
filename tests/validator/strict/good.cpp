// Correct code. The validator must accept every function here.
#include <auxid/validator.hpp>

#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

AU_PROFILE(strict);

namespace good
{
  // The case Clang's lifetimebound cannot describe: the word outlives the parser.
  class AU_LIFETIME(text) Parser
  {
    std::string_view AU_IN(text) m_src;

public:
    explicit Parser(std::string_view AU_IN(text) src) : m_src(src)
    {
    }

    auto word() const -> std::string_view AU_IN(text)
    {
      return m_src.substr(0, 1);
    }
  };

  auto first_word(std::string_view text) -> std::string_view
  {
    const Parser p(text);
    return p.word();
  }

  // The lifetime survives a template, although Clang drops the annotation.
  template<typename T> class Box
  {
    T m_value;

public:
    explicit Box(T value) : m_value(value)
    {
    }

    auto get() const -> T
    {
      return m_value;
    }

    auto ref() const -> const T &
    {
      return m_value;
    }
  };

  auto through_box(const std::string &s) -> std::string_view
  {
    const Box<std::string_view> b(s);
    if (b.ref().empty())
      return b.ref();
    return b.get();
  }

  auto through_two_boxes(const int *AU_IN(a) p) -> const int *AU_IN(a)
  {
    const Box<const int *> inner(p);
    const Box<Box<const int *>> outer(inner);
    return outer.get().get();
  }

  auto pick(const std::string &AU_IN(a) x, const std::string &AU_IN(b) y) -> const std::string &AU_IN(a)
  {
    return y.empty() ? x : x; // expect: likely-bug
  }

  auto use_pick(const std::string &AU_IN(a) x) -> const std::string &AU_IN(a)
  {
    const std::string local = "short-lived";
    return pick(x, local);
  }

  auto element(std::vector<int> &v) -> int &
  {
    v.push_back(1);
    int &r = v[0];
    r = 2;
    return r;
  }

  // A borrow nobody uses again may end.
  auto reborrow() -> int
  {
    std::vector<int> v{1, 2, 3};
    int &r = v[0];
    r += 1;
    const int copy = v[1];
    v.push_back(copy);
    const int a = v[0] + v[1];
    const int &x = v[0];
    const int &y = v[1];
    return a + x + y;
  }

  auto size_in_argument(std::vector<int> &v) -> void
  {
    v.push_back(static_cast<int>(v.size()));
  }

  auto moves() -> std::string
  {
    std::string a = "text";
    std::string b = std::move(a);
    a = "again";
    b += a;
    return b;
  }

  auto owned() -> int
  {
    auto p = std::make_unique<int>(3);
    *p = 4;
    const auto q = std::move(p);
    return *q;
  }

  auto maybe(std::optional<int> o) -> int
  {
    if (o.has_value())
      return *o;
    return o.value_or(3);
  }

  // Both sides of a stored borrow have one name, so callers know they are linked.
  auto replace(std::string_view AU_IN(a) & out, const std::string &AU_IN(a) s) -> void
  {
    out = s;
  }

  auto use_replace(const std::string &s) -> std::string_view
  {
    std::string_view v = "static";
    replace(v, s);
    return v;
  }

  enum class Color
  {
    Red,
    Green,
  };

  auto name(Color c) -> std::string_view AU_IN(static)
  {
    switch (c)
    {
    case Color::Red:
      return "red";
    case Color::Green:
      return "green";
    }
    return "?";
  }

  struct AU_LIFETIME(a) AU_LIFETIME(b) Pair
  {
    std::string_view AU_IN(a) first;
    std::string_view AU_IN(b) second;
  };

  // Two lifetimes in one class stay apart.
  auto keep_first(std::string_view a) -> std::string_view
  {
    const std::string local = "gone soon";
    const Pair p{a, local};
    return p.first;
  }

  // A change on one path does not end a borrow made on another.
  auto separate_paths(bool c) -> char
  {
    std::string s = "text";
    std::string_view v = "static";
    if (c)
      v = s;
    else
      s.push_back('x');
    return v[0];
  }

  class Counter
  {
    int m_n = 0;

public:
    auto add(int n) -> Counter &
    {
      m_n += n;
      return *this;
    }

    auto value() const -> int
    {
      return m_n;
    }
  };

  auto chained() -> int
  {
    Counter c;
    c.add(1).add(2);
    return c.value();
  }

  auto trusted_block(std::vector<int> &v) -> int
  {
    int n = 0;
    AU_TRUSTED("data() is not in the model, and the vector was just checked to have an element")
    {
      n = v.empty() ? 0 : *v.data();
    }
    return n;
  }

  auto sum_first(std::span<const int> s) -> int
  {
    return s.empty() ? 0 : s[0];
  }

  auto use_span() -> int
  {
    const std::vector<int> v{1, 2};
    return sum_first(v);
  }
} // namespace good
