// Built with exceptions. This is what older C++ is full of. What Strict does not allow is reported, and the rest of the
// function still checked.
#include <auxid/validator.hpp>
#include <cstddef>
#include <memory>
#include <stdexcept>
#include <string>
#include <string_view>

AU_PROFILE(strict);

struct Owner
{
  int *p = nullptr; // expect: raw-pointer
};

struct Wrong : std::runtime_error // expect: exception
{
  using std::runtime_error::runtime_error;
};

auto null(const std::unique_ptr<int> &p) -> int // expect: exception-border
{
  if (p == NULL)
    return 0;
  return *p;
}

// A throw ends the path, so there is no missing return.
auto throws(int n) -> int
{
  if (n > 1)
    return n;
  throw 1; // expect: exception
}

// What a macro for `assert(false)` becomes.
auto never(int n) -> int
{
  if (n > 1)
    return n;
  do
  {
    if (!(false))
      throw 1; // expect: exception
  } while (0);
}

auto catches() -> std::size_t
{
  std::string s = "a";
  const std::string_view v = s;
  try // expect: exception
  {
    s = "x";
  }
  catch (...)
  {
  }
  return v.size(); // expect: invalidated-borrow
}

auto not_always(std::string s) -> std::size_t
{
  const std::string_view v = s;
  if (true)
    s = "x";
  return v.size(); // expect: invalidated-borrow
}
