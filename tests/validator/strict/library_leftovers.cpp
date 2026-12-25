// What the library leaves behind or lets through, although its own checks are on.
#include <auxid/validator.hpp>
#include <algorithm>
#include <memory>
#include <string>
#include <utility>
#include <vector>

AU_PROFILE(strict);

// It may count on what it owns, but not after a move.
class Box
{
  std::unique_ptr<int> m_value;
  AU_INVARIANT(m_value != nullptr);

public:
  explicit Box(int n) : m_value(std::make_unique<int>(n)) {}

  auto get() const -> int
  {
    return *m_value;
  }
};

struct Holder
{
  Box box;
};

auto leaves_empty_ones(std::vector<Box> &v) -> int
{
  auto it = std::remove_if(v.begin(), v.end(), [](const Box &b) { return b.get() == 1; }); // expect: unknown-library
  return it != v.end() ? it->get() : 0; // expect: unknown-library // expect: maybe-empty
}

auto leaves_them_in_members(std::vector<Holder> &v) -> void
{
  static_cast<void>(std::remove_if(v.begin(), v.end(), [](const Holder &h) { return h.box.get() == 1; })); // expect: unknown-library
}

auto leaves_them_as_a_range(std::vector<Box> &v) -> void
{
  std::ranges::remove_if(v, [](const Box &b) { return b.get() == 1; }); // expect: unknown-library // expect: ignored-result
}

auto erased_later(std::vector<Box> &v) -> void
{
  const auto it = std::remove_if(v.begin(), v.end(), [](const Box &b) { return b.get() == 1; }); // expect: unknown-library
  v.erase(it, v.end()); // expect: unknown-library
}

auto fine_erased_at_once(std::vector<Box> &v) -> void
{
  v.erase(std::remove_if(v.begin(), v.end(), [](const Box &b) { return b.get() == 1; }), v.end());
}

auto fine_erase_if(std::vector<Box> &v) -> void
{
  std::erase_if(v, [](const Box &b) { return b.get() == 1; });
}

auto fine_nothing_promised(std::vector<std::string> &v) -> bool
{
  const auto it = std::remove_if(v.begin(), v.end(), [](const std::string &s) { return s.empty(); });
  return it != v.end();
}

// s[s.size()] is there, but it has to stay null.
auto set_any(std::string &s, std::size_t i) -> void
{
  s[i] = 'x'; // expect: string-end
}

auto set_through_a_name(std::string &s, std::size_t i) -> void
{
  char &c = s[i]; // expect: string-end
  c = 'x';
}

auto count_any(std::string &s, std::size_t i) -> void
{
  ++s[i]; // expect: string-end
}

auto hand_out(std::string &s, std::size_t i) -> char &
{
  return s[i]; // expect: string-end
}

auto swap_two(std::string &s, std::size_t i, std::size_t j) -> void
{
  std::swap(s[i], s[j]); // expect: string-end
}

auto set_one_of_two(std::string &s, bool b) -> void
{
  (b ? s[1] : s[2]) = 'x'; // expect: string-end
}

auto set_in_a_lambda(std::string &s, std::size_t i) -> void
{
  const auto set = [&s, i] { s[i] = 'x'; }; // expect: string-end
  set();
}

auto set_in_an_element(std::vector<std::string> &v) -> void
{
  v[0][0] = 'x'; // expect: string-end
}

auto fine_at(std::string &s, std::size_t i) -> void
{
  s.at(i) = 'x';
}

auto fine_read(std::string &s, std::size_t i) -> bool
{
  const char &c = s[i];
  return c == 'x' || s[i] == 'y';
}

auto fine_each(std::string &s) -> void
{
  for (char &c : s)
    c = 'x';
}

auto fine_vector(std::vector<char> &v, std::size_t i) -> void
{
  v[i] = 'x';
}

// Without an object to work on, as in C++23.
struct Same
{
  static auto operator()(const std::string &s) -> const std::string &
  {
    return s;
  }
};

auto fine_static_call(const std::string &s) -> bool
{
  return Same()(s).empty();
}

auto static_call_dangles() -> const std::string &
{
  const std::string s = "text";
  return Same()(s); // expect: dangling-borrow
}
