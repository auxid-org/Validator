// Base classes, virtual functions, lambdas, pointers, arrays and ranges: what is accepted, and attacks on it.
#include <auxid/validator.hpp>

#include "trusted.hpp"

#include <algorithm>
#include <optional>
#include <source_location>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

AU_PROFILE(strict);

namespace classes
{
  // ---- Accepted ----

  class Shape
  {
public:
    Shape() = default;

    explicit Shape(int sides) : m_sides(sides)
    {
    }

    Shape(const Shape &) = default;
    auto operator=(const Shape &) -> Shape & = default;
    virtual ~Shape() = default;

    virtual auto name() const -> const std::string & = 0;

    auto sides() const -> int
    {
      return m_sides;
    }

private:
    int m_sides = 0;
  };

  class Square : public Shape
  {
public:
    Square() : Square("square")
    {
    }

    explicit Square(std::string name) : Shape(4), m_name(std::move(name))
    {
    }

    auto name() const -> const std::string & override
    {
      return m_name;
    }

    auto same(const Square &other) const -> bool
    {
      return this == &other;
    }

private:
    std::string m_name;
  };

  auto length(const Shape &s) -> std::size_t
  {
    return s.name().size() + static_cast<std::size_t>(s.sides());
  }

  auto use_square() -> std::size_t
  {
    const Square s;
    return length(s);
  }

  auto line(std::source_location at = std::source_location::current()) -> unsigned
  {
    return at.line();
  }

  auto where() -> unsigned
  {
    return line();
  }

  auto count_with_lambda(const std::vector<int> &v) -> int
  {
    int n = 0;
    auto add = [&n](int x) { n += x; };
    for (const int x : v)
      add(x);
    return n;
  }

  template<typename F> auto twice(F &&f) -> int
  {
    const int first = f(1);
    return first + f(2);
  }

  auto use_twice(const std::string &s) -> int
  {
    const int size = static_cast<int>(s.size());
    return twice([size](int x) { return x * size; });
  }

  auto arrays() -> int
  {
    int a[3] = {1, 2, 3};
    int sum = a[0];
    for (const int x : a)
      sum += x;
    return sum;
  }

  // C++ does not say which call comes first, and `f` may change something.
  template<typename F> auto unordered_calls(F &&f) -> int
  {
    return f(1) + f(2); // expect: unsequenced
  }

  auto use_unordered() -> int
  {
    int n = 0;
    return unordered_calls([&n](int x) { return n += x; });
  }

  struct Pair
  {
    std::string a;
    std::string b;

    Pair() = default;

    Pair(Pair &&other) noexcept : a(std::move(other.a)), b(std::move(other.b))
    {
    }
  };

  auto move_members() -> std::size_t
  {
    Pair p;
    const std::string a = std::move(p.a);
    p.a = "again";
    return a.size() + p.a.size() + p.b.size();
  }

  auto view_through_lambda(const std::string &s) -> std::size_t
  {
    std::string_view v;
    const auto set = [&v](const std::string &from) { v = from; };
    set(s);
    return v.size();
  }

  // ---- Moving members ----

  auto moved_member() -> std::size_t
  {
    Pair p;
    const std::string a = std::move(p.a);
    return a.size() + p.a.size(); // expect: use-after-move
  }

  auto whole_after_member() -> std::size_t
  {
    Pair p;
    const std::string a = std::move(p.a);
    const Pair q = std::move(p); // expect: use-after-move
    return a.size() + q.b.size();
  }

  auto member_of_borrow(Pair &p) -> std::string
  {
    return std::move(p.a); // expect: move-from-borrow
  }

  auto member_after_whole() -> std::size_t
  {
    Pair p;
    const Pair q = std::move(p);
    p.a = "again"; // expect: use-after-move
    return q.a.size();
  }

  auto borrow_of_moved_member() -> char
  {
    Pair p;
    const std::string_view v = p.a;
    const std::string a = std::move(p.a);
    return v[0]; // expect: invalidated-borrow
  }

  auto moved_in_lambda() -> std::size_t
  {
    std::string s = "text";
    auto take = [&s] { return std::move(s); }; // expect: move-from-borrow
    const std::string a = take();
    return a.size();
  }

  // A pointer to itself, which `s` would take along when it is copied out.
  struct AU_LIFETIME(a) Link
  {
    int n = 0;
    const int *AU_IN(a) p = nullptr;
  };

  auto self_link() -> bool
  {
    const int *p = nullptr;
    {
      Link s;
      const auto tie = [&s] { s.p = &s.n; };
      tie();
      p = s.p; // expect: invalidated-borrow
    }
    return p == nullptr;
  }

  // ---- Base classes and virtual functions ----

  auto base_dies() -> int
  {
    const Shape *p = nullptr;
    {
      const Square s;
      p = &s;
    }
    return p == nullptr; // expect: dangling-borrow
  }

  auto name_dies() -> char
  {
    std::string_view v;
    {
      const Square s;
      const Shape &b = s;
      v = b.name();
    }
    return v[0]; // expect: dangling-borrow
  }

  struct AU_LIFETIME(a) View : Shape
  {
    const std::string &AU_IN(a) text;

    explicit View(const std::string &AU_IN(a) t) : text(t)
    {
    }

    auto name() const -> const std::string & override
    {
      return text; // expect: lifetime-mismatch
    }
  };

  auto forget_borrows(const std::string &s) -> std::size_t
  {
    const View v(s);
    return length(v); // expect: unsupported
  }

  struct Picker
  {
    Picker() = default;
    Picker(const Picker &) = default;
    auto operator=(const Picker &) -> Picker & = default;
    virtual ~Picker() = default;

    virtual auto pick(const int &AU_IN(a) x, const int &AU_IN(b) y) const -> const int &AU_IN(a)
    {
      return x;
    }
  };

  struct WrongPicker : Picker
  {
    auto pick(const int &AU_IN(a) x, const int &AU_IN(b) y) const -> const // expect: annotation-mismatch
        int &AU_IN(b) override
    {
      return y;
    }
  };

  // ---- Lambdas ----

  auto lambda_outlives() -> int
  {
    std::optional<int> out;
    auto make = [] {
      int local = 3;
      return [&local] { return local; }; // expect: dangling-borrow
    };
    return make()();
  }

  auto captured_dies() -> std::size_t
  {
    std::string_view v;
    const auto read = [&v] { return v.size(); };
    {
      const std::string s = "inner";
      v = s; // The lambda still borrows v.
    }
    return read(); // expect: invalidated-borrow
  }

  auto captured_grows() -> int
  {
    std::vector<int> v = {1};
    const int &first = v[0];
    auto grow = [&v] { v.push_back(2); };
    grow();
    return first; // expect: invalidated-borrow
  }

  auto stored_through_lambda() -> std::size_t
  {
    std::string_view v;
    {
      const std::string s = "inner";
      const auto set = [&v](const std::string &from) { v = from; };
      set(s);
    }
    return v.size(); // expect: dangling-borrow
  }

  auto two_copies() -> int
  {
    int n = 0;
    auto add = [&n] { return ++n; };
    auto other = add; // expect: copied-lambda
    return other();
  }

  auto lambda_result() -> std::size_t
  {
    std::string_view v;
    {
      const std::string s = "inner";
      const auto view = [&s]() -> std::string_view { return s; };
      v = view();
    }
    return v.size(); // expect: dangling-borrow
  }

  auto returns_lambda(const std::string &s)
  {
    const std::string copy = s;
    return [&copy] { return copy.size(); }; // expect: dangling-borrow
  }

  template<typename F> auto call_during(F &&f, std::vector<int> &v) -> int
  {
    const int &first = v[0];
    f();
    return first;
  }

  auto change_during() -> int
  {
    std::vector<int> v = {1};
    return call_during([&v] { v.push_back(2); }, v); // expect: conflicting-borrow
  }

  // ---- Pointers and arrays ----

  auto pointer_grows() -> bool
  {
    std::vector<int> v = {1};
    const int *p = &v[0];
    v.push_back(2);
    return p == nullptr; // expect: invalidated-borrow
  }

  auto outside() -> int
  {
    const int a[2] = {1, 2};
    return a[2]; // expect: bounds
  }

  auto unknown_index(int i) -> int
  {
    const int a[2] = {1, 2};
    const int &x = a[i]; // expect: bounds
    return x;
  }

  auto array_dies() -> int
  {
    const int *p = nullptr;
    {
      int a[2] = {1, 2};
      p = &a[1];
    }
    return p == nullptr; // expect: dangling-borrow
  }

  auto from_pointer(const char *p) -> std::size_t
  {
    const std::string s = p; // expect: raw-pointer
    return s.size();
  }

  auto bigger(const std::string &s) -> std::string_view
  {
    const std::string t = "local";
    return std::max(s, t); // expect: dangling-borrow
  }

  auto forwarded_twice(std::string &&s) -> std::size_t
  {
    const std::string a = std::forward<std::string>(s);
    return a.size() + s.size(); // expect: use-after-move
  }
} // namespace classes
