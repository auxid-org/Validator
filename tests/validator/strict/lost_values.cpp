// Values that get lost without a word: a forgotten case, and a number in a type that is too small.
#include <auxid/validator.hpp>
#include <cstddef>
#include <cstdint>
#include <vector>

AU_PROFILE(strict);

enum class Color
{
  Red,
  Green,
  Blue,
  Crimson = Red,
};

enum Level : unsigned char
{
  Low = 1,
  Middle = 2,
  High = 3,
};

auto forgets(Color c) -> int
{
  switch (c) // expect: missing-case
  {
  case Color::Red:
    return 1;
  case Color::Green:
    return 2;
  }
  return 0;
}

auto forgets_most(Level l) -> int
{
  int n = 0;
  switch (l) // expect: missing-case
  {
  case Low:
    n = 1;
    break;
  }
  return n;
}

template <typename E>
auto forgets_in_a_template(E e) -> bool
{
  switch (e) // expect: missing-case
  {
  case E::Red:
    return true;
  }
  return false;
}

auto use(Color c) -> bool
{
  return forgets_in_a_template(c);
}

auto fine_all(Color c) -> int
{
  switch (c)
  {
  case Color::Red:
  case Color::Green:
    return 1;
  case Color::Blue:
    break;
  }
  return 0;
}

auto fine_number(int n) -> int
{
  switch (n)
  {
  case 1:
    return 2;
  }
  return 0;
}

auto narrows(std::size_t n) -> std::uint8_t
{
  return n; // expect: narrowing
}

auto narrows_a_size(const std::vector<int> &v) -> int
{
  return v.size(); // expect: narrowing
}

auto takes(short) -> void
{
}

auto narrows_an_argument(int n) -> void
{
  takes(n); // expect: narrowing
}

auto narrows_a_constant() -> std::uint8_t
{
  return 300; // expect: narrowing
}

auto drops_digits(double d) -> int
{
  int n = d; // expect: narrowing
  n *= 1.5;  // expect: narrowing
  return n;
}

#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wimplicit-int-conversion"
auto hidden_by_a_pragma(int n) -> std::uint8_t
{
  return n; // expect: narrowing
}
#pragma clang diagnostic pop

#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wunknown-attributes"
[[gnu::strange_thing]] auto hides_an_attribute() -> int // expect: banned
{
  return 1;
}
#pragma clang diagnostic pop

template <typename T>
auto narrows_in_a_template(long n) -> T
{
  return n; // expect: narrowing
}

auto use_both(long n) -> long
{
  return narrows_in_a_template<long>(n) + narrows_in_a_template<short>(n);
}

auto fine_said(std::size_t n) -> std::uint8_t
{
  return static_cast<std::uint8_t>(n);
}

auto fine_fits(unsigned n) -> std::uint8_t
{
  const std::uint8_t low = n & 0xff;
  const char digit = '0' + n % 10;
  return digit == '0' ? low : 7;
}

auto fine_sign(int n) -> std::size_t
{
  return n;
}
