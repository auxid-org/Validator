// Programs written to get past the checker. Each one is a real bug that must be reported.
#include <auxid/validator.hpp>

#include "trusted.hpp"

#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

AU_PROFILE(strict);

namespace attacks
{
  // `break` leaves the scope of `s` early.
  auto break_leaves_scope(int k) -> char
  {
    std::string_view v = "static";
    switch (k)
    {
    case 1: {
      const std::string s = "inner";
      v = s;
      break;
    }
    }
    return v[0]; // expect: dangling-borrow
  }

  // A global is initialized before any function runs, by code no function check sees.
  const std::string_view g_dangling = std::string("temporary"); // expect: unsupported

  // A misspelled lifetime must not mean "borrows from nothing".
  AU_TRUSTED("test") auto misspelled(const std::string &AU_IN(text) s) -> std::string_view AU_IN(txet)
  {
    return s;
  }

  auto use_misspelled() -> char
  {
    const std::string s = "text";
    return misspelled(s)[0]; // expect: missing-lifetime
  }

  struct Loud
  {
    int n = 0;

    ~Loud()
    {
    }
  };

  auto destroy_twice() -> void
  {
    Loud l;
    l.~Loud(); // expect: unsupported
  }

  class Arrow
  {
    Loud m_loud;

public:
    AU_TRUSTED("test") auto operator->() const -> const Loud *
    {
      return &m_loud;
    }
  };

  auto user_arrow() -> int
  {
    const Arrow a;
    const int &r = a->n;
    return r;
  }

  class AU_LIFETIME(text) Reader
  {
    std::string_view AU_IN(text) m_text;

public:
    explicit Reader(std::string_view AU_IN(text) t) : m_text(t)
    {
    }

    auto set(std::string_view AU_IN(text) t) -> void
    {
      m_text = t;
    }

    auto set_wrong(std::string_view t) -> void
    {
      m_text = t;
    } // expect: lifetime-mismatch

    auto text() const -> std::string_view AU_IN(text)
    {
      return m_text;
    }
  };

  auto stored_by_method() -> char
  {
    Reader r("static");
    {
      const std::string s = "inner";
      r.set(s);
    }
    return r.text()[0]; // expect: dangling-borrow
  }

  template<typename T> auto put(std::vector<T> &to, const T &x) -> void
  {
    to.push_back(x);
  }

  auto stored_by_template() -> char
  {
    std::vector<std::string_view> all;
    {
      const std::string s = "inner";
      const std::string_view v = s;
      put(all, v);
    }
    return all[0][0]; // expect: dangling-borrow
  }

  auto stored_through_element() -> char
  {
    std::vector<std::string_view> all;
    all.push_back("static");
    std::string_view &e = all[0];
    {
      const std::string s = "inner";
      e = s;
    }
    return all[0][0]; // expect: dangling-borrow
  }

  auto stored_through_optional() -> char
  {
    std::optional<std::string_view> o = "static";
    {
      const std::string s = "inner";
      *o = s;
    }
    return (*o)[0]; // expect: dangling-borrow
  }

  auto c_string() -> bool
  {
    std::string s = "text";
    const char *p = s.c_str();
    s.push_back('x');
    return p == nullptr; // expect: invalidated-borrow
  }

  auto temporary_object() -> char
  {
    const std::string_view v = Reader(std::string("temporary")).text();
    return v[0]; // expect: dangling-borrow
  }

  auto temporary_through_trusted() -> int
  {
    const int &r = trusted_call(1);
    return r; // expect: dangling-borrow
  }

  auto moved_into_argument(std::string a, const std::string &b) -> size_t
  {
    return a.size() + b.size();
  }

  auto move_and_use() -> size_t
  {
    std::string s = "text";
    return moved_into_argument(std::move(s), s); // expect: use-after-move
  }

  auto conditional_target(bool c) -> int
  {
    std::vector<int> a{1};
    std::vector<int> b{2};
    int &r = a[0];
    std::vector<int> &either = c ? a : b;
    either.push_back(3);
    return r; // expect: invalidated-borrow
  }

  auto alias_of_alias() -> int
  {
    std::vector<int> v{1};
    std::vector<int> &a = v;
    std::vector<int> &b = a;
    int &r = b[0];
    v.clear();
    return r; // expect: invalidated-borrow
  }

  auto field_of_borrowed() -> int
  {
    std::pair<std::vector<int>, int> p{std::vector<int>{1}, 2};
    const int &r = p.first[0];
    p = std::pair<std::vector<int>, int>{std::vector<int>{}, 0};
    return r; // expect: invalidated-borrow
  }

  auto self_assignment_argument(std::string &s) -> void
  {
    const std::string_view v = s;
    s = "new";
    static_cast<void>(v.size()); // expect: invalidated-borrow
  }

  auto short_circuit(std::vector<int> &v) -> int
  {
    const int &r = v[0];
    const bool b = r > 0 && (v = std::vector<int>{}).empty();
    return b ? r : 0; // expect: invalidated-borrow
  }

  auto forward_reference(std::string &&s) -> std::string_view
  {
    return s;
  }

  auto keeps_moved() -> char
  {
    std::string_view v = "static";
    {
      std::string s = "inner";
      v = forward_reference(std::move(s));
    }
    return v[0]; // expect: dangling-borrow
  }

  auto held_across_call(std::string_view &AU_IN(o) out, std::string &s) -> void
  {
    static_cast<void>(out);
    s.clear();
  }

  auto view_of_mutable_argument() -> void
  {
    std::string s = "text";
    std::string_view v = s;
    held_across_call(v, s); // expect: conflicting-borrow
  }

  // ---- Second round

  auto nested_switch(int k) -> char
  {
    std::string_view v = "static";
    switch (k)
    {
    case 1: {
      const std::string outer = "outer";
      switch (k + 1)
      {
      case 2:
        v = outer;
        break;
      }
      break;
    }
    }
    return v[0]; // expect: dangling-borrow
  }

  auto early_return_of_local(bool c) -> std::string_view AU_IN(static)
  {
    std::string s = "text";
    std::string_view v = "static";
    if (c)
    {
      v = s;
      return v; // expect: dangling-borrow
    }
    return v;
  }

  auto address_of_parameter(int x) -> const int *AU_IN(static)
  {
    const int &r = x;
    return &r; // expect: dangling-borrow
  }

  template<typename T> class Cell
  {
    T m_value;

public:
    explicit Cell(T v) : m_value(v)
    {
    }

    auto set(const T &v) -> void
    {
      m_value = v;
    }

    auto ref() -> T &
    {
      return m_value;
    }

    auto get() const -> const T &
    {
      return m_value;
    }
  };

  auto stored_in_template_class() -> char
  {
    Cell<std::string_view> c("static");
    {
      const std::string s = "inner";
      const std::string_view v = s;
      c.set(v);
    }
    return c.get()[0]; // expect: dangling-borrow
  }

  auto stored_through_returned_reference() -> char
  {
    Cell<std::string_view> c("static");
    {
      const std::string s = "inner";
      c.ref() = s;
    }
    return c.get()[0]; // expect: dangling-borrow
  }

  auto two_mutable_references_from_methods() -> int
  {
    Cell<std::vector<int>> c(std::vector<int>{1});
    std::vector<int> &a = c.ref();
    std::vector<int> &b = c.ref();
    b.clear();
    return a[0]; // expect: invalidated-borrow
  }

  auto unique_inside() -> int
  {
    Cell<int> c(1);
    auto p = std::make_unique<std::vector<int>>();
    p->push_back(1);
    const int &r = (*p)[0];
    p.reset();
    c.set(2);
    return r; // expect: invalidated-borrow
  }

  auto optional_of_vector() -> int
  {
    std::optional<std::vector<int>> o = std::vector<int>{1};
    const int &r = (*o)[0];
    o->push_back(2);
    return r; // expect: invalidated-borrow
  }

  auto moved_container() -> char
  {
    std::string s = "text";
    std::vector<std::string_view> a;
    a.push_back(s);
    const std::vector<std::string_view> b = std::move(a);
    s.clear();
    return b[0][0]; // expect: invalidated-borrow
  }

  auto copied_view_chain() -> char
  {
    std::string s = "text";
    const std::string_view a = s;
    const std::string_view b = a.substr(1);
    const std::optional<std::string_view> c = b;
    s = "other";
    return c.value()[0]; // expect: invalidated-borrow
  }

  auto lifetime_laundering(const std::string &AU_IN(a) s, std::string_view AU_IN(b) & out) -> void
  {
    std::string_view &alias = out;
    const std::string_view v = s;
    alias = v;
  } // expect: lifetime-mismatch

  auto launder_through_class(std::string_view AU_IN(a) x, std::string_view AU_IN(b) y) -> std::string_view AU_IN(b)
  {
    Reader r(y);
    r.set(x);
    return r.text(); // expect: lifetime-mismatch
  }

  auto by_value_parameter(std::string s) -> std::string_view AU_IN(static)
  {
    return s; // expect: dangling-borrow
  }

  auto default_label(int k, std::vector<int> &v) -> int
  {
    int &r = v[0];
    switch (k)
    {
    case 0:
      return 0;
    case 1:
      v.pop_back(); // Falls through.
    default:
      r = 1; // expect: invalidated-borrow
    }
    return 0;
  }

  auto temporary_vector_element() -> int
  {
    const int &r = std::vector<int>{1, 2}[0];
    return r; // expect: dangling-borrow
  }

  auto in_condition() -> int
  {
    std::vector<int> v{1};
    if (const int &r = v[0]; r > 0)
    {
      v.clear();
      return r; // expect: invalidated-borrow
    }
    return 0;
  }

  struct AU_LIFETIME(a) View
  {
    std::string_view AU_IN(a) text = "static";
  };

  auto field_assignment() -> char
  {
    View w;
    {
      const std::string s = "inner";
      w.text = s;
    }
    return w.text[0]; // expect: dangling-borrow
  }

  auto field_through_reference() -> char
  {
    View w;
    View &r = w;
    {
      const std::string s = "inner";
      r.text = s;
    }
    return w.text[0]; // expect: dangling-borrow
  }

  auto field_out(std::string_view &AU_IN(o) out) -> void
  {
    out = "static";
  }

  auto set_field(std::string_view AU_IN(a) & out, std::string_view AU_IN(a) in) -> void
  {
    out = in;
  }

  auto field_as_argument() -> char
  {
    View w;
    {
      const std::string s = "inner";
      set_field(w.text, s);
    }
    return w.text[0]; // expect: dangling-borrow
  }

  auto pair_of_views() -> char
  {
    std::vector<std::pair<int, std::string_view>> all;
    {
      const std::string s = "inner";
      const std::pair<int, std::string_view> p{1, s};
      all.push_back(p);
    }
    return all[0].second[0]; // expect: dangling-borrow
  }

  auto writes_shared_view_target(std::vector<int> &v) -> void
  {
    const std::vector<int> &c = v;
    const int &r = c[0];
    v[0] = 5;
    static_cast<void>(r + 1); // expect: invalidated-borrow
  }

  // Conversions that happen inside the library.
  auto optional_from_string() -> char
  {
    std::string s = "text";
    const std::optional<std::string_view> o = s;
    s.clear();
    return (*o)[0]; // expect: invalidated-borrow
  }

  auto optional_assigned_string() -> char
  {
    std::optional<std::string_view> o;
    {
      const std::string s = "inner";
      o = s;
    }
    return (*o)[0]; // expect: dangling-borrow
  }

  auto value_or_string(std::optional<std::string_view> AU_IN(static) o) -> char
  {
    std::string s = "text";
    const std::string_view v = o.value_or(s);
    s.clear();
    return v[0]; // expect: invalidated-borrow
  }

  auto pair_from_pair() -> char
  {
    std::pair<int, std::string> owner{1, "text"};
    const std::pair<int, std::string_view> p = owner;
    owner.second.clear();
    return p.second[0]; // expect: invalidated-borrow
  }

  auto list_of_views() -> char
  {
    std::string s = "text";
    const std::vector<std::string_view> v{s, "static"};
    s.clear();
    return v[1][0]; // expect: invalidated-borrow
  }
} // namespace attacks
