// Function pointers, deleters, variadic classes, moves out of borrows, and what trusted code mentions.
#include <auxid/validator.hpp>

#define AU_UNSAFE [[clang::suppress("au::unsafe")]]

#include <cstdlib>
#include <memory>
#include <string>
#include <string_view>
#include <tuple>
#include <vector>

AU_PROFILE(strict);

namespace pointers
{
  using Pick = const std::string &(*)(const std::string &);
  using Two = const std::string &(*)(const std::string &, const std::string &);
  using Run = int (*)(int);
  using Keep = void (*)(std::vector<std::string_view> &, const std::string &);
  using Peek = int (*)(int *);

  auto same(const std::string &s) -> const std::string &
  {
    return s;
  }

  auto first(const std::string &AU_IN(a) x, const std::string &AU_IN(b) y) -> const std::string &AU_IN(a)
  {
    return y.empty() ? x : x; // expect: likely-bug
  }

  auto twice(int x) -> int
  {
    return x * 2;
  }

  template<class T> auto generic(T x) -> T
  {
    return x;
  }

  AU_TRUSTED("reads one number") auto read(int *p) -> int // expect: missing-mark
  {
    return *p;
  }

  auto good(Run f, int x) -> int
  {
    if (f)
      return f(x);
    return twice(x);
  }

  auto also_good(Run f, int x) -> int
  {
    if (f == nullptr)
      return 0;
    const Run g = &twice;
    const Run h = generic<int>;
    return (*f)(x) + g(x) + h(x) + good(twice, x);
  }

  auto null(Run f, int x) -> int
  {
    return f(x); // expect: maybe-empty
  }

  auto null_again(Run f, int x) -> int
  {
    if (f)
      f = nullptr;
    return f(x); // expect: maybe-empty
  }

  auto wrong_branch(Run f, int x) -> int
  {
    if (f != nullptr)
      return 0;
    return f(x); // expect: maybe-empty
  }

  auto element(const std::vector<Run> &v) -> int
  {
    return v[0](1); // expect: maybe-empty
  }

  auto dangles() -> std::size_t
  {
    const Pick f = &same;
    const std::string &r = f(std::string("a temporary that is long enough"));
    return r.size(); // expect: dangling-borrow
  }

  auto ends() -> std::size_t
  {
    const Pick f = &same;
    std::string s = "text";
    const std::string &r = f(s);
    s.clear();
    return r.size(); // expect: invalidated-borrow
  }

  auto annotated() -> void
  {
    const Two f = &first; // expect: annotation-mismatch
    static_cast<void>(f);
  }

  auto unclear(Two f, const std::string &s) -> std::size_t
  {
    if (f)
      return f(s, s).size(); // expect: missing-lifetime
    return 0;
  }

  auto keep(std::vector<std::string_view AU_IN(a)> &v, const std::string &AU_IN(a) s) -> void
  {
    v.push_back(s);
  }

  auto keeps() -> void
  {
    const Keep f = &keep; // expect: annotation-mismatch
    static_cast<void>(f);
  }

  auto writes() -> void
  {
    const Peek f = &read; // expect: raw-pointer
    static_cast<void>(f);
  }

  auto unchecked() -> void
  {
    const Run f = &std::abs; // expect: unchecked-call
    static_cast<void>(f);
  }

  auto from_lambda() -> int
  {
    const Run f = [](int x) { return x; }; // expect: unsupported
    return f ? f(1) : 0;
  }

  struct Handler
  {
    Run run = nullptr;

    auto operator()(int x) const -> int
    {
      if (run)
        return run(x);
      return 0;
    }

    auto careless(int x) const -> int
    {
      return run(x); // expect: maybe-empty
    }
  };
} // namespace pointers

// Everything that is made later would use it.
auto operator new(std::size_t) -> void * // expect: unsupported
{
  return nullptr;
}

namespace raw_results
{
  auto allocate(std::size_t n) -> void *
  {
    // SAFETY: malloc has no conditions.
    AU_UNSAFE return std::malloc(n);
  }

  AU_TRUSTED("wrong on purpose") auto silent(int n) -> char *
  {
    static thread_local char buffer[4];
    buffer[0] = static_cast<char>(n);
    return buffer;
  }

  auto local() -> char *
  {
    char buffer[4] = {};
    return buffer; // expect: dangling-borrow
  }

  auto use() -> bool
  {
    return allocate(4) != nullptr;
  }

  auto use_silent() -> bool
  {
    return silent(4) != nullptr; // expect: missing-lifetime
  }

  // The body shows that it is never gone.
  auto name() -> const char *
  {
    return "x";
  }
} // namespace raw_results

namespace deleters
{
  struct Free
  {
    auto operator()(int *p) const -> void
    {
      if (p)
      {
        // SAFETY: a unique_ptr hands over what it owns, once.
        AU_UNSAFE delete p;
      }
    }
  };

  struct Other
  {
    auto operator()(int *p) const -> void
    {
      // SAFETY: as above.
      AU_UNSAFE delete p;
    }
  };

  struct Forgets
  {
    auto operator()(int *) const -> void
    {
    }
  };

  struct OwnPointer
  {
    using pointer = int *;

    auto operator()(int *p) const -> void
    {
      // SAFETY: as above.
      AU_UNSAFE delete p;
    }
  };

  using Box = std::unique_ptr<int, Free>;

  auto make(int x) -> Box
  {
    // SAFETY: the pointer is new, and only the box gets it.
    AU_UNSAFE return Box(new int(x));
  }

  auto good() -> int
  {
    Box b = make(1);
    if (!b)
      return 0;
    *b += 1;
    const Box c = std::move(b);
    b = nullptr;
    b.reset();
    return c ? *c : 0;
  }

  auto empty() -> int
  {
    const Box b;
    return *b; // expect: maybe-empty
  }

  auto dangles() -> int
  {
    Box b = make(1);
    if (!b)
      return 0;
    const int &r = *b;
    b.reset();
    return r; // expect: invalidated-borrow
  }

  auto adopts(int *p) -> void
  {
    const Box b(p); // expect: raw-pointer
  }

  auto forgets(const std::unique_ptr<int, Forgets> &) -> void // expect: unsupported
  {
  }

  auto own_pointer(const std::unique_ptr<int, OwnPointer> &) -> void // expect: unsupported
  {
  }

  auto function(const std::unique_ptr<int, void (*)(int *)> &) -> void // expect: unsupported
  {
  }

  auto standard(std::unique_ptr<int> p) -> std::unique_ptr<int>
  {
    return p;
  }

  // A deleter that is made from another one. A trusted constructor says that it destroys the same objects.
  struct TakesOver
  {
    TakesOver() = default;

    AU_TRUSTED("both use delete") TakesOver(const Free &)
    {
    }

    auto operator()(int *p) const -> void
    {
      // SAFETY: as above.
      AU_UNSAFE delete p;
    }
  };

  struct SaysNothing
  {
    SaysNothing() = default;

    SaysNothing(const Free &)
    {
    }

    auto operator()(int *p) const -> void
    {
      // SAFETY: as above.
      AU_UNSAFE delete p;
    }
  };

  auto converts() -> int
  {
    std::unique_ptr<int, TakesOver> p = make(1);
    p = make(2);
    return p ? *p : 0;
  }

  auto unsaid() -> void
  {
    std::unique_ptr<int, SaysNothing> p = make(1); // expect: banned
    p = make(2);                                   // expect: banned
  }
} // namespace deleters

namespace packs
{
  template<class... Ts> struct Count
  {
    int n = static_cast<int>(sizeof...(Ts));
  };

  template<class... Ts> struct Holds
  {
    std::tuple<Ts...> all; // expect: missing-lifetime
  };

  auto good(const Count<int, std::string> &c) -> int
  {
    return c.n + Count<>{}.n;
  }

  auto bad(const std::string &s) -> std::size_t
  {
    const Holds<std::string_view> h{std::tuple<std::string_view>(s)};
    return std::get<0>(h.all).size();
  }

  auto volatile_inside(const Count<volatile int> &) -> void // expect: unsupported
  {
  }
} // namespace packs

namespace moves
{
  struct Node
  {
    std::string name;
    std::vector<int> all;

    auto swap_in(Node &&other) -> Node
    {
      Node old(std::move(*this));
      name = std::move(other.name);
      all = std::move(other.all);
      return old;
    }

    auto half(Node &&other) -> Node
    {
      Node old(std::move(*this));
      name = std::move(other.name);
      return old; // expect: move-from-borrow
    }

    auto too_soon() -> std::size_t
    {
      const Node old(std::move(*this));
      const std::size_t n = name.size(); // expect: use-after-move
      name = "";
      all = std::vector<int>{};
      return n;
    }

    auto take() && -> std::string
    {
      return std::move(name);
    }

    auto leak() & -> std::string
    {
      return std::move(name); // expect: move-from-borrow
    }

    auto sometimes(bool b) -> void
    {
      const std::string old = std::move(name);
      if (b)
        name = old + "x";
    } // expect: move-from-borrow
  };

  auto replace(std::string &s) -> std::string
  {
    std::string old = std::move(s);
    s = "new";
    return old;
  }

  auto shared(const std::string &s) -> std::string
  {
    return std::move(s); // expect: move-const expect: move-from-borrow
  }

  auto taken_twice() -> std::size_t
  {
    Node n;
    const std::string a = std::move(n).take();
    return a.size() + n.name.size(); // expect: use-after-move
  }

  auto through_element(std::vector<std::string> &v) -> std::size_t
  {
    std::string &r = v[0];
    const std::string a = std::move(r);
    return a.size() + v[0].size(); // expect: use-after-move
  }

  auto in_a_loop(std::string &s, int n) -> void
  {
    for (int i = 0; i < n; ++i)
      const std::string a = std::move(s); // expect: use-after-move
    s = "";
  }
} // namespace moves

namespace mentions
{
  class Buffer
  {
    std::vector<char> m_data;
    std::size_t m_used = 0;

public:
    auto next(std::size_t n) -> char *
    {
      // SAFETY: only the address is computed.
      AU_UNSAFE char *p = m_data.data() + m_used;
      m_used += n;
      return p;
    }

    auto stale(std::size_t n) -> char *
    {
      // SAFETY: only the address is computed.
      AU_UNSAFE char *p = m_data.data() + m_used;
      m_data.resize(n);
      return p; // expect: invalidated-borrow
    }
  };

  auto by_value(std::size_t n) -> void *
  {
    // SAFETY: malloc has no conditions.
    AU_UNSAFE void *p = std::malloc(n);
    return p;
  }

  auto by_address(std::size_t n) -> void *
  {
    // SAFETY: wrong on purpose.
    AU_UNSAFE void *p = &n;
    return p; // expect: dangling-borrow
  }

  auto by_reference(int n) -> int *
  {
    // SAFETY: wrong on purpose.
    AU_UNSAFE int *p = [&n] {
      int &r = n;
      return n == 0 ? &r : &r; // expect: likely-bug
    }();
    return p; // expect: dangling-borrow
  }

  auto local_class(int n) -> int
  {
    struct Guard
    {
      int x;

      auto get() const -> const int &
      {
        const int copy = x;
        return copy; // expect: dangling-borrow
      }
    };
    enum class Kind
    {
      A
    };
    return Guard{n}.get() + static_cast<int>(Kind::A);
  }
} // namespace mentions
