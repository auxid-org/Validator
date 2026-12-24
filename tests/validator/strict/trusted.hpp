#pragma once
#include <auxid/validator.hpp>

#include <string>

AU_PROFILE(trusted, "a test file standing in for an operating system wrapper");

inline auto trusted_call(const int &x) -> const int &
{
  return x;
}

namespace trusted
{
  struct Base
  {
    int n = 0;
    Base() = default;
    Base(const Base &) = default;
    virtual ~Base() = default;
  };

  struct Derived : Base
  {
    int m = 0;
  };

  inline auto write_to(int *p) -> void
  {
    if (p != nullptr)
      *p = 1;
  }

  struct Pick
  {
    virtual auto pick(const std::string &AU_IN(a) s) const -> const std::string &AU_IN(a)
    {
      return s;
    }
  };
} // namespace trusted
