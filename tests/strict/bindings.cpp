// Structured bindings: `auto [a, b] = x` is one hidden variable, and the names are its members.
#include <auxid/validator.hpp>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <tuple>
#include <utility>
#include <vector>

AU_PROFILE(strict);

struct Both
{
  std::string text;
  std::unique_ptr<int> owner;
  int number = 0;
};

struct AU_LIFETIME(a) View
{
  std::string_view AU_IN(a) text;
  int number = 0;
};

struct Derived : Both
{
};

auto make() -> Both
{
  return {"abc", std::make_unique<int>(1), 2};
}

auto make_pair() -> std::pair<std::string, int>
{
  return {"abc", 1};
}

auto use(std::string s) -> int
{
  return static_cast<int>(s.size() % 100);
}

auto change(int &a, int &b) -> void
{
  a = b;
}

// Right.
auto copies() -> int
{
  auto [text, owner, number] = make();
  number = 3;
  const auto [first, second] = make_pair();
  if (!owner)
    return second;
  return use(std::move(text)) + number + second + use(first) + *owner;
}

auto loops(const std::vector<std::pair<std::string, int>> &m) -> int
{
  int last = 0;
  for (const auto &[key, value] : m)
    if (key == "x")
      last = value;
  return last;
}

auto changes(std::vector<std::pair<int, int>> &v) -> void
{
  for (auto &[a, b] : v)
    a = b;
}

auto two_at_once(std::pair<int, int> &p) -> void
{
  auto &[a, b] = p;
  change(a, b);
}

auto one_moved() -> int
{
  auto [text, owner, number] = make();
  const int n = use(std::move(text));
  return owner ? n + number : 0;
}

auto view_of(const View AU_IN(a) & v) -> std::string_view AU_IN(a)
{
  const auto &[text, number] = v;
  return text;
}

auto parts(const Both &AU_IN(a) b) -> const std::string &AU_IN(a)
{
  const auto &[text, owner, number] = b;
  return text;
}

// Wrong.
auto moved_twice() -> int
{
  auto [text, owner, number] = make();
  const int n = use(std::move(text));
  return n + use(text); // expect: use-after-move
}

auto moved_whole() -> int
{
  Both b = make();
  auto &[text, owner, number] = b;
  const Both other = std::move(b);
  return use(text) + other.number; // expect: invalidated-borrow
}

auto unchecked() -> int
{
  auto [text, owner, number] = make();
  return *owner; // expect: maybe-empty
}

auto returns_local() -> const std::string &AU_IN(static)
{
  const auto [text, number] = make_pair();
  return text; // expect: dangling-borrow
}

auto out_of_scope() -> char
{
  std::string_view v = "abc";
  {
    auto [text, number] = make_pair();
    v = text;
  }
  return v.empty() ? 'a' : v.front(); // expect: dangling-borrow
}

auto pair_changed() -> int
{
  std::pair<std::string, int> p = make_pair();
  auto &[text, number] = p;
  const std::string_view v = text;
  p.first = "a longer text than before";
  return static_cast<int>(v.size() % 100); // expect: invalidated-borrow
}

auto container_changed() -> int
{
  std::vector<std::pair<int, int>> v = {{1, 2}};
  auto &[a, b] = v[0];
  v.push_back({3, 4});
  return a; // expect: invalidated-borrow
}

auto changed_in_loop(std::vector<std::pair<int, int>> &v) -> void
{
  for (const auto &[a, b] : v) // expect: invalidated-borrow
    v.push_back({a, b});
}

auto same_twice(std::pair<int, int> &p) -> void
{
  auto &[a, b] = p;
  change(a, a); // expect: conflicting-borrow
}

auto lender_and_part(std::pair<int, int> &p) -> int
{
  auto &[a, b] = p;
  change(p.first, b); // expect: conflicting-borrow
  return a;
}

auto from_view() -> std::string_view AU_IN(static)
{
  const std::string s = "abc";
  const auto [text, number] = View{s, 1};
  return text; // expect: dangling-borrow
}

auto temporary() -> int
{
  const auto &[text, number] = make_pair(); // It lives as long as the names.
  return static_cast<int>(text.size() % 100) + number;
}

auto view_of_temporary() -> int
{
  const auto [text, number] = View{std::string("a long text that needs memory"), 1};
  return static_cast<int>(text.size() % 100); // expect: dangling-borrow
}

// The names count in trusted code too.
auto trusted_block() -> int
{
  std::pair<std::string, int> p = make_pair();
  auto &[text, number] = p;
  const std::string_view v = text;
  AU_TRUSTED("changes it")
  {
    text.clear();
  }
  return static_cast<int>(v.size() % 100); // expect: invalidated-borrow
}

// A lambda can capture them.
auto captured() -> int
{
  const auto [text, number] = make_pair();
  const auto f = [&] { return number; };
  return f();
}

auto captured_by_name() -> int
{
  auto [text, number] = make_pair();
  const auto f = [text] { return text.size(); };
  return f() > 3 ? 1 : 0;
}

auto captured_and_changed() -> int
{
  auto [text, number] = make_pair();
  const auto f = [&number] { number = 3; };
  const int &old = number;
  f(); // expect: invalidated-borrow
  return old;
}

auto from_tuple() -> int
{
  const auto [a, b] = std::tuple<int, int>(1, 2); // expect: unsupported
  return 0;
}

auto from_array() -> int
{
  const int x[2] = {1, 2};
  const auto [a, b] = x; // expect: unsupported
  return 0;
}

auto from_base(const Derived &d) -> int
{
  const auto &[text, owner, number] = d; // expect: unsupported
  return 0;
}
