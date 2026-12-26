// Built with exceptions. Every function that Strict relies on has to be the end of the way for one.
// There is one report for the file. The lines with `noted` are in its notes, which link.py checks.
#include <auxid/validator.hpp>

#include <string>
#include <vector>

AU_PROFILE(strict);

auto third(const std::vector<int> &v) -> int // expect: exception-border
{
  return v.at(3);
}

auto third_or_stop(const std::vector<int> &v) noexcept -> int
{
  return v.at(3);
}

struct Shape
{
  std::string name;

  Shape() noexcept = default;

  explicit Shape(int sides) : name(std::to_string(sides)) // noted
  {
  }

  virtual ~Shape()
  {
    name.clear();
  }

  virtual auto area() const -> int // noted
  {
    return 0;
  }
};

struct Square final : Shape
{
  int side = 0;

  auto area() const noexcept -> int override
  {
    return side * side;
  }
};

template <typename T>
auto twice(const T &x) noexcept(sizeof(T) < 5) -> T // noted
{
  return x + x;
}

auto both() noexcept -> int
{
  const auto one = [](int n) -> int { return n; }; // noted
  const auto two = [](int n) noexcept -> int { return n; };
  return one(1) + two(2) + twice(3) + static_cast<int>(twice(4LL));
}

AU_TRUSTED("only adds") auto add(int a, int b) -> int // noted
{
  return a + b;
}

// The way in from code that throws.
AU_TRUSTED("whatever is thrown ends here") auto length_of(int n) noexcept -> int
{
  try
  {
    return static_cast<int>(std::string(static_cast<std::size_t>(n), 'x').size());
  }
  catch (...)
  {
    return -1;
  }
}

consteval auto four() -> int
{
  return 4;
}

auto main() -> int
{
  return four() - 4;
}
