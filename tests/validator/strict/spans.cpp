// Spans that can change their elements, as members and in lambdas.
#include <auxid/validator.hpp>
#include <span>
#include <string>
#include <utility>
#include <vector>

AU_PROFILE(strict);

struct AU_LIFETIME(a) Window
{
  explicit Window(std::span<int> AU_IN(a) s) : items(s)
  {
  }

  auto set(int x) -> void
  {
    items[0] = x;
  }

  auto get() const -> int
  {
    return items[0];
  }

  auto all() -> std::span<int>
  {
    return items;
  }

  auto wrong() const -> void
  {
    items[0] = 1; // expect: mutable-from-shared
  }

  std::span<int> AU_IN(a) items;
};

struct AU_LIFETIME(a) Last : Window
{
  explicit Last(std::span<int> AU_IN(a) s) : Window(s)
  {
  }

  auto in_base() const -> void
  {
    items[0] = 1; // expect: mutable-from-shared
  }
};

struct AU_LIFETIME(a) Name
{
  std::string &AU_IN(a) text;
};

struct AU_LIFETIME(a) Longer : Name
{
  auto in_base() const -> void
  {
    text += "x"; // expect: mutable-from-shared
  }
};

struct AU_LIFETIME(a) Twice
{
  explicit Twice(std::span<int> AU_IN(a) s) : x(s), y(s) // expect: use-after-move
  {
  }

  std::span<int> AU_IN(a) x;
  std::span<int> AU_IN(a) y;
};

// Right.
auto make(std::span<int> AU_IN(a) s) -> Window AU_IN(a)
{
  return Window(s);
}

auto one_by_one(std::vector<int> &v) -> int
{
  Window w(v);
  w.set(1);
  w.all()[0] = 2;
  Window other = std::move(w);
  other.items[0] = 3;
  return v[0];
}

auto in_lambda(std::span<int> s) -> void
{
  const auto f = [s] { s[0] = 1; };
  f();
  const auto g = [](std::span<int> t) { t[0] = 2; };
  g(s);
  s[0] = 3;
}

// Wrong.
auto two_ways(std::vector<int> &v) -> void
{
  Window a(v);
  Window b(v);
  a.set(1); // expect: invalidated-borrow
}

auto copied(const Window &w) -> int
{
  const Window c = w; // expect: copied-lambda
  return c.get();
}

auto behind_lambda(std::span<int> s) -> int
{
  const auto f = [s] { s[0] = 1; };
  const int &x = s[0];
  f(); // expect: invalidated-borrow
  return x;
}

auto gone() -> int
{
  std::span<int> k;
  {
    std::vector<int> v = {1};
    std::span<int> s = v;
    k = s.first(1);
  }
  return k[0]; // expect: dangling-borrow
}
