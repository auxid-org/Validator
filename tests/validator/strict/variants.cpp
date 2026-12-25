// A std::variant that is asked by hand, and words from a list of literals.
#include <auxid/validator.hpp>
#include <array>
#include <string>
#include <string_view>
#include <utility>
#include <variant>
#include <vector>

AU_PROFILE(strict);

struct Circle
{
  int radius;
};
struct Named
{
  std::string name;
};
using Shape = std::variant<Circle, Named>;

auto fine_area(const Shape &s) -> int
{
  if (std::holds_alternative<Circle>(s))
  {
    const Circle &c = std::get<Circle>(s);
    return 3 * c.radius * c.radius;
  }
  return static_cast<int>(std::get<Named>(s).name.size());
}

auto fine_change(Shape &s) -> void
{
  if (std::holds_alternative<Named>(s))
    std::get<Named>(s).name += "!";
  else
    s = Named{"new"};
}

auto replaced(Shape &s) -> int
{
  const std::string &name = std::get<Named>(s).name;
  s = Circle{1};
  return static_cast<int>(name.size()); // expect: invalidated-borrow
}

auto of_one_that_is_gone() -> int
{
  const std::string *none = nullptr;
  static_cast<void>(none);
  std::string_view name;
  {
    const Shape s = Named{"a text that is on the heap, for sure"};
    name = std::get<Named>(s).name;
  }
  return static_cast<int>(name.size()); // expect: dangling-borrow
}

auto view_in_a_variant() -> int
{
  std::variant<int, std::string_view> v = 0;
  {
    const std::string text = "a text that is on the heap, for sure";
    v = std::string_view(text);
  }
  return static_cast<int>(std::get<std::string_view>(v).size()); // expect: dangling-borrow
}

auto view_put_in() -> int
{
  std::variant<int, std::string_view> v = std::string_view("x");
  {
    const std::string text = "a text that is on the heap, for sure";
    std::get<std::string_view>(v) = text;
  }
  return static_cast<int>(std::get<1>(v).size()); // expect: dangling-borrow
}

auto fine_words() -> int
{
  int n = 0;
  for (const std::string_view word : {"yes", "no"})
    n += static_cast<int>(word.size());
  for (const std::string word : {"yes", "no"})
    n += static_cast<int>(word.size());
  constexpr const char *const names[] = {"a", "b"};
  for (const std::string_view name : names)
    n += static_cast<int>(name.size());
  return n;
}

auto words_that_may_be_null(const char *first) -> int
{
  int n = 0;
  for (const std::string_view word : {"yes", first}) // expect: raw-pointer
    n += static_cast<int>(word.size());
  return n;
}

auto words_with_a_gap() -> int
{
  int n = 0;
  constexpr const char *const names[3] = {"a", "b"};
  for (const std::string_view name : names) // expect: raw-pointer
    n += static_cast<int>(name.size());
  return n;
}
