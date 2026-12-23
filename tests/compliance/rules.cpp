// Each marked line breaks a rule of the contract that is not about borrows.
#include <auxid/validator.hpp>

#include <iostream> // not-compliant
#include <new>
#include <string>
#include <typeinfo>

AU_PROFILE(strict);

enum class Color
{
  Red,
  Green,
};

struct Base
{
  virtual ~Base() = default;
  explicit operator bool() const { return true; }
  Base &operator=(const Base &) = default;
  int old_method() const { return 1; } // not-compliant
  auto new_method() const -> int { return 1; }
};

int old_style() { return 1; } // not-compliant
static void old_declaration(); // not-compliant
template<typename T> T old_template(T t) { return t; } // not-compliant
extern "C" int shared_with_c(int x);
auto deduced() { return 1; } // not-compliant
template<typename T> auto new_template(T t) -> T { return t; }

auto lambdas() -> int
{
  const auto f = [] { return 1; };
  return f() + old_template(1) + new_template(1) + old_template(2);
}

auto name(Color c) -> int
{
  switch (c)
  {
  case Color::Red:
    return 1;
  default: // not-compliant
    return 2;
  }
}

auto number(int c) -> int
{
  switch (c)
  {
  case 1:
    return 1;
  default: // Not an enum.
    return 2;
  }
}

AU_TRUSTED("only here to be read")
auto trusted(Base *b) -> int
{
  int *p = new int(1); // not-compliant
  delete p;            // not-compliant
  alignas(int) unsigned char room[sizeof(int)];
  int *q = new (room) int(2);
  int *r = new (std::nothrow) int(3); // not-compliant
  delete r;                           // not-compliant
  return *q + (dynamic_cast<Base *>(b) != nullptr) + (typeid(*b) == typeid(Base)); // not-compliant
}
