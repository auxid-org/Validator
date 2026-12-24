// Built with exceptions. NULL, throw, try, new and delete, and conditions that are always the same.
#include <auxid/validator.hpp>
#include <cstddef>
#include <memory>
#include <string>
#include <string_view>
AU_PROFILE(strict);

struct P
{
  std::unique_ptr<int> p;
};

auto t01(int n) -> int
{
  if (n > 1)
    return n;
  throw 1;
}

auto t02(const std::unique_ptr<int> &p) -> int
{
  if (p == NULL)
    return 0;
  return *p;
}

auto t03(const std::unique_ptr<int> &p) -> int
{
  if (p != NULL)
    return 0;
  return *p;
}

auto t04(const int *p) -> bool
{
  return p == NULL;
}

auto t05() -> const int *AU_IN(static)
{
  return NULL;
}

auto t06() -> int
{
  int *p = new int(3);
  delete p;
  return 1;
}

auto t07() -> int
{
  try
  {
    return 1;
  }
  catch (...)
  {
    return 2;
  }
}

auto t08() -> std::size_t
{
  std::string s = "a";
  const std::string_view v = s;
  try
  {
    s = "x";
  }
  catch (...)
  {
  }
  return v.size();
}

auto t09() -> int
{
  const std::unique_ptr<int> p(new int(1));
  return p ? *p : 0;
}

auto t10(std::unique_ptr<int> p) -> int
{
  if (!p)
    return 0;
  p.reset(NULL);
  return *p;
}

auto t11(std::unique_ptr<int> p) -> int
{
  if (!p)
    return 0;
  p = NULL;
  return *p;
}

auto t12(int n) -> int
{
  return n > 1 ? n : throw 1;
}

auto t13() -> int
{
  const int *p = NULL;
  return *p;
}

auto t14() -> std::string
{
  return std::string(NULL);
}

#include <stdexcept>

auto t15(int n) -> int
{
  if (n > 1)
    return 1;
  if (!(false))
  {
    do
    {
      if (!false)
        throw 1;
    } while (0);
  }
}

auto t16(const std::unique_ptr<int> &p) -> int
{
  if (false)
  {
    return 1;
  }
  return *p;
}

auto t17(std::string s) -> std::size_t
{
  const std::string_view v = s;
  if (true)
  {
    s = "x";
  }
  else
  {
  }
  return v.size();
}

auto t18(std::string s) -> std::size_t
{
  const std::string_view v = s;
  if (false)
  {
    s = "x";
  }
  return v.size();
}

auto t19(std::string s) -> std::size_t
{
  const std::string_view v = s;
  if (false)
  {
    s = "x";
    return v.size();
  }
  return 1;
}

struct Err : std::runtime_error
{
  using std::runtime_error::runtime_error;
};

struct Ptr
{
  int *p = nullptr;
};

auto t20(int n) -> int
{
  constexpr bool k = sizeof(int) == 8;
  if (k)
  {
    return n;
  }
}

auto t21(std::string s, int n) -> std::size_t
{
  const std::string_view v = s;
  if (n > 1 || true)
  {
    s = "x";
  }
  return v.size();
}
