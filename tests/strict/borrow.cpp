// Known-bad programs. Each `expect` names the rule that must be reported on its line, and nothing else may be.
#include <auxid/validator.hpp>

#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

AU_PROFILE(strict);

namespace bad
{
  auto grow(std::vector<int> &v) -> void
  {
    v.push_back(1);
  }

  // The four cases Clang's -Wlifetime-safety was tried on.
  auto push_while_borrowed() -> int
  {
    std::vector<int> v{1};
    int &r = v[0];
    v.push_back(2);
    return r; // expect: invalidated-borrow
  }

  auto push_in_callee() -> int
  {
    std::vector<int> v{1};
    const int &r = v[0];
    grow(v);
    return r; // expect: invalidated-borrow
  }

  auto add(std::vector<int> &to, const std::vector<int> &from) -> void
  {
    to.push_back(from[0]);
  }

  auto same_twice() -> void
  {
    std::vector<int> v{1, 2};
    add(v, v); // expect: conflicting-borrow
  }

  class AU_LIFETIME(text) Parser
  {
    std::string_view AU_IN(text) m_src;

public:
    explicit Parser(std::string_view AU_IN(text) src) : m_src(src)
    {
    }

    auto word() const -> std::string_view AU_IN(text)
    {
      return m_src;
    }

    auto wrong() const -> std::string_view
    {
      return m_src; // expect: lifetime-mismatch
    }
  };

  auto local_text() -> std::string_view AU_IN(static)
  {
    const std::string s = "local text";
    const Parser p(s);
    return p.word(); // expect: dangling-borrow
  }

  // Lifetimes through templates.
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

  auto box_dangles() -> std::string_view AU_IN(static)
  {
    const std::string s = "local";
    const Box<std::string_view> b(s);
    return b.get(); // expect: dangling-borrow
  }

  auto box_ref_dangles(std::string_view AU_IN(a) s) -> const std::string_view AU_IN(a) & AU_IN(static)
  {
    const Box<std::string_view> b(s);
    return b.ref(); // expect: dangling-borrow
  }

  auto nested_box(std::string &s) -> char
  {
    const Box<std::string_view> inner(s);
    const Box<Box<std::string_view>> outer(inner);
    s.push_back('x');
    return outer.get().get()[0]; // expect: invalidated-borrow
  }

  auto temporary() -> char
  {
    const std::string_view v = std::string("temporary");
    return v[0]; // expect: dangling-borrow
  }

  auto stored_view() -> char
  {
    std::vector<std::string_view> all;
    {
      const std::string s = "inner";
      all.push_back(s);
    }
    return all[0][0]; // expect: dangling-borrow
  }

  auto wrong_parameter(const std::string &AU_IN(a) x, const std::string &AU_IN(b) y) -> const std::string &AU_IN(a)
  {
    if (x.empty())
      return y; // expect: lifetime-mismatch
    return x;
  }

  auto out_parameter(std::string_view &out, const std::string &s) -> void
  {
    out = s;
  } // expect: lifetime-mismatch

  auto out_local(std::string_view &out) -> void
  {
    const std::string s = "local";
    out = s;
  } // expect: dangling-borrow

  auto ambiguous(const std::string &a, const std::string &b) -> std::string_view // expect: missing-lifetime
  {
    return a.empty() ? b : a;
  }

  auto moved() -> size_t
  {
    std::string a = "text";
    const std::string b = std::move(a);
    return a.size(); // expect: use-after-move
  }

  auto maybe_moved(bool c) -> size_t
  {
    std::string a = "text";
    if (c)
    {
      const std::string b = std::move(a);
    }
    return a.size(); // expect: use-after-move
  }

  auto move_ends_borrow() -> char
  {
    std::string a = "text";
    const std::string_view v = a;
    const std::string b = std::move(a);
    return v[0]; // expect: invalidated-borrow
  }

  auto move_out(std::string &s) -> std::string
  {
    return std::move(s); // expect: move-from-borrow
  }

  auto two_mutable() -> void
  {
    int x = 0;
    int &a = x;
    int &b = x;
    b = 1;
    a = 2; // expect: invalidated-borrow
  }

  auto read_while_mutable() -> int
  {
    int x = 0;
    int &a = x;
    const int y = x;
    a = 2; // expect: invalidated-borrow
    return y;
  }

  auto reborrow() -> void
  {
    std::vector<int> v{1};
    std::vector<int> &a = v;
    int &r = a[0];
    a.push_back(1);
    r = 3; // expect: invalidated-borrow
  }

  auto one_branch(bool c) -> int
  {
    std::vector<int> v{1};
    const int &r = v[0];
    if (c)
      v.clear();
    return r; // expect: invalidated-borrow
  }

  auto chosen(bool c) -> int
  {
    std::vector<int> a{1};
    std::vector<int> b{2};
    const int &r = c ? a[0] : b[0];
    b.clear();
    return r; // expect: invalidated-borrow
  }

  auto unsequenced(std::vector<int> &v) -> int
  {
    int i = 0;
    return v[0] + (i = 1) + i; // expect: unsequenced
  }

  auto through_pointer(const std::unique_ptr<std::vector<int>> &p) -> void
  {
    if (p)
      p->push_back(1); // expect: mutable-from-shared
  }

  auto pointer_alias() -> int
  {
    auto p = std::make_unique<std::vector<int>>();
    p->push_back(1);
    int &r = (*p)[0];
    p->push_back(2);
    return r; // expect: invalidated-borrow
  }

  auto optional_reset() -> int
  {
    std::optional<int> o = 3;
    const int &r = *o;
    o.reset();
    return r; // expect: invalidated-borrow
  }

  auto span_dangles(std::vector<int> &v) -> int
  {
    const std::span<const int> s = v;
    v.push_back(1);
    return s[0]; // expect: invalidated-borrow
  }

  auto switched(int k) -> int
  {
    std::vector<int> v{1};
    const int &r = v[0];
    switch (k)
    {
    case 1:
      v.clear();
      break;
    default:
      break;
    }
    return r; // expect: invalidated-borrow
  }

  auto returned_reference(int by_value) -> const int &AU_IN(static)
  {
    return by_value; // expect: dangling-borrow
  }

  auto reassigned() -> char
  {
    std::string_view v = "static";
    {
      const std::string s = "inner";
      std::string_view &w = v;
      w = s;
    }
    return v[0]; // expect: dangling-borrow
  }

  auto address() -> bool
  {
    const int *p = nullptr;
    {
      const int x = 1;
      p = &x;
    }
    return p == nullptr; // expect: dangling-borrow
  }

  // A destructor counts as a use.
  class AU_LIFETIME(a) Holder
  {
    const std::string &AU_IN(a) m_s;

public:
    explicit Holder(const std::string &AU_IN(a) s) : m_s(s)
    {
    }

    ~Holder()
    {
      const size_t n = m_s.size();
      static_cast<void>(n);
    }
  };

  auto destructor_order() -> void
  {
    std::string s = "text";
    const Holder h(s);
    s.clear();
  } // expect: invalidated-borrow

  auto trusted_changes(std::vector<int> &v) -> int
  {
    const int &r = v[0];
    AU_TRUSTED("test")
    {
      v.shrink_to_fit();
    }
    return r; // expect: invalidated-borrow
  }

  auto element_into_itself(std::vector<int> &v) -> void
  {
    v.push_back(v[0]); // expect: conflicting-borrow
  }

  auto read_during_update(std::vector<int> &v) -> void
  {
    int &r = v[0];
    r += v.size() > 2 ? 1 : 0; // expect: invalidated-borrow
  }

  auto assigned_view() -> char
  {
    std::optional<std::string_view> o;
    {
      const std::string s = "inner";
      const std::string_view v = s;
      o = v;
    }
    return (*o)[0]; // expect: dangling-borrow
  }

  auto make_pair_dangle() -> char
  {
    std::pair<int, std::string_view> p{1, "x"};
    {
      const std::string s = "inner";
      p.second = s;
    }
    return p.second[0]; // expect: dangling-borrow
  }
} // namespace bad
