// Statement expressions, `({ ... })`, and the AU_TRY that Auxid builds from them. The first half is correct and must be
// accepted. The second half must be refused.
#include <auxid/validator.hpp>

#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

AU_PROFILE(strict);

#define TRY(expr)                                                                                                      \
  __extension__({                                                                                                      \
    auto tried = (expr);                                                                                               \
    if (!tried.has_value())                                                                                            \
      return std::nullopt;                                                                                             \
    std::move(*tried);                                                                                                 \
  })

namespace blocks
{
  auto half(int x) -> std::optional<int>
  {
    if (x % 2 != 0)
      return std::nullopt;
    return x / 2;
  }

  auto name(int x) -> std::optional<std::string>
  {
    if (x < 0)
      return std::nullopt;
    return std::string("a name that is too long to be stored inside");
  }

  auto part(std::string_view s) -> std::optional<std::string_view>
  {
    if (s.empty())
      return std::nullopt;
    return s;
  }

  auto add(int a, int b) -> int
  {
    return a + b;
  }

  auto length(const std::string &s, int extra) -> int
  {
    return static_cast<int>(s.size() % 100) + extra;
  }

  // ---- Correct

  auto as_value(int x) -> std::optional<int>
  {
    const int h = TRY(half(x));
    return half(h);
  }

  auto as_owner(int x) -> std::optional<std::string>
  {
    std::string s = TRY(name(x));
    s += TRY(name(x + 1));
    s = TRY(name(x + 2));
    TRY(name(x + 3));
    return s;
  }

  auto nested(int x) -> std::optional<int>
  {
    return TRY(half(TRY(half(x))));
  }

  auto as_arguments(int x) -> std::optional<int>
  {
    return add(TRY(half(x)), TRY(half(x + 2)));
  }

  auto on_the_result(int x) -> std::optional<int>
  {
    return static_cast<int>(TRY(name(x)).size() % 10);
  }

  auto as_condition(int x) -> std::optional<int>
  {
    if (TRY(half(x)) > 3)
      return 1;
    return 2;
  }

  auto in_a_loop(const std::vector<int> &v) -> std::optional<int>
  {
    int sum = 0;
    for (const int x : v)
      sum += TRY(half(x));
    return sum;
  }

  auto keeps_its_borrow(std::string_view s) -> std::optional<std::string_view>
  {
    const std::string_view p = TRY(part(s));
    return p.substr(0, 1);
  }

  auto in_a_lambda(int x) -> std::optional<int>
  {
    const auto f = [](int y) -> std::optional<int> { return TRY(half(y)) + 1; };
    return f(x);
  }

  // ---- Refused

  auto from_a_temporary(int x) -> std::optional<size_t>
  {
    const std::string_view p = TRY(part(std::string("a long text that only lives here"))); // expect: dangling-borrow
    return p.size() + static_cast<size_t>(x);
  }

  auto from_a_local() -> int
  {
    const std::string_view s = __extension__({
      const std::string inner("a long text that only lives here");
      std::string_view{inner};
    }); // expect: dangling-borrow
    return static_cast<int>(s.size() % 10);
  }

  auto to_a_local(std::string_view keep, int x) -> std::optional<std::string_view>
  {
    if (x == 9)
      return keep;
    const std::string s = TRY(name(x));
    return TRY(part(s)); // expect: dangling-borrow
  }

  auto two_owners(int x) -> std::optional<std::string>
  {
    return TRY(name(x)) + TRY(name(x)); // expect: unsupported
  }

  auto owner_beside(int x) -> std::optional<int>
  {
    return length(std::string("another text that needs memory"), TRY(half(x))); // expect: unsupported
  }

  auto changes_what_is_borrowed(std::vector<int> &v) -> int
  {
    const int &first = v[0];
    const int n = __extension__({
      v.push_back(1);
      3;
    });
    return first + n; // expect: invalidated-borrow
  }

  auto moved_twice(std::string s) -> size_t
  {
    const std::string t = __extension__({ std::move(s); });
    return t.size() + s.size(); // expect: use-after-move
  }

  auto pending_borrow(std::vector<int> &v) -> int
  {
    return add(v[0], __extension__({ // expect: unsequenced
      v.clear();
      1;
    }));
  }

  auto leaves_the_loop(int x) -> int
  {
    while (x < 10)
    {
      x += __extension__({
        if (x == 5)
          break; // expect: unsupported
        1;
      });
    }
    return x;
  }

  auto loops_inside(int x) -> int
  {
    return __extension__({
      int n = 0;
      while (n < x) // expect: unsupported
        ++n;
      n;
    });
  }

  auto bad_return(const int &x) -> const int &
  {
    const int y = __extension__({
      const int inner = x;
      if (inner > 3)
        return inner; // expect: dangling-borrow
      inner;
    });
    return y > 0 ? x : x; // expect: likely-bug
  }
} // namespace blocks
