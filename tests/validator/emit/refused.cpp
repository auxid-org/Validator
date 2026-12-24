// Code that is fine to run but must not be translated, because its meaning would be lost without a warning.
#include <auxid/validator.hpp>

#include <string>

AU_PROFILE(strict);

namespace refused
{
  struct Loud
  {
    int n;

    ~Loud()
    {
      const int zero = 0;
      const int panic = 1 / zero;
      static_cast<void>(panic);
    }
  };

  auto destructor(int x) -> int
  {
    AU_PROVEN;
    const Loud loud{x}; // expect: not-translatable
    return loud.n;
  }

  auto reference(int &x) -> int // expect: not-translatable
  {
    AU_PROVEN;
    x = 1;
    return x;
  }

  auto floating(double x) -> bool // expect: not-translatable
  {
    AU_PROVEN;
    return x > 1.0;
  }

  auto library(const std::string &s) -> bool // expect: not-translatable
  {
    AU_PROVEN;
    return s.empty();
  }

  auto trusted(int x) -> int
  {
    AU_PROVEN;
    AU_TRUSTED("test") // expect: not-translatable
    {
      x = 1;
    }
    return x;
  }

  auto inner_assignment(int x) -> int
  {
    AU_PROVEN;
    int y = 0;
    const int z = (y = x); // expect: not-translatable
    return z;
  }

  auto recursion(int x) -> int
  {
    AU_PROVEN;
    return x == 0 ? 0 : recursion(x - 1); // expect: not-translatable // expect: recursion
  }

  AU_TRUSTED("test") auto opaque(int x) -> int // expect: not-translatable
  {
    return x;
  }

  auto calls_trusted(int x) -> int
  {
    AU_PROVEN;
    return opaque(x);
  }

  // The inner break leaves the switch, not the loop, and must not be taken for the other.
  auto break_inside_case(int x) -> int
  {
    AU_PROVEN;
    int n = 0;
    while (n < 10)
    {
      ++n;
      switch (x) // expect: not-translatable
      {
      case 1:
        if (n == 5)
          break;
        n += 2;
        break;
      default:
        break;
      }
    }
    return n;
  }

  auto condition_variable(int x) -> int
  {
    AU_PROVEN;
    while (const int y = x) // expect: not-translatable
      x = y - 1;
    return x;
  }

  auto range_for(const std::string &s) -> int // expect: not-translatable
  {
    AU_PROVEN;
    int n = 0;
    for (const char c : s)
      n += c;
    return n;
  }

  auto changed_through_reference(int x) -> int
  {
    AU_PROVEN;
    int &r = x; // expect: not-translatable
    while (r > 0)
      r -= 1;
    return x;
  }
} // namespace refused
