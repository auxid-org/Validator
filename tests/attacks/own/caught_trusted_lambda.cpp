// Lambdas with nothing but a trusted block, which may change whatever they captured.
#include <auxid/validator.hpp>
#include <string>
#include <utility>
AU_PROFILE(strict);

auto t01() -> int
{
  int b = 1;
  const auto f = [&] {
    AU_TRUSTED("x")
    {
      b = 3;
    }
  };
  const int &x = b;
  f();
  return x;
}

auto t02() -> int
{
  int b = 1;
  const auto f = [&b] {
    AU_TRUSTED("x")
    {
      b = 3;
    }
  };
  const int &x = b;
  f();
  return x;
}

auto t03() -> int
{
  int b = 1;
  const auto f = [&b] {
    b = 2;
    AU_TRUSTED("x")
    {
      b = 3;
    }
  };
  const int &x = b;
  f();
  return x;
}

auto t04() -> std::size_t
{
  std::string b;
  const auto f = [&b] {
    AU_TRUSTED("x")
    {
      b = "3";
    }
  };
  const auto &x = b;
  f();
  return x.size();
}

auto t05() -> int
{
  auto [a, b] = std::pair<int, int>(1, 2);
  const auto f = [&b] {
    AU_TRUSTED("x")
    {
      b = 3;
    }
  };
  const int &x = b;
  f();
  return x + a;
}

auto t06() -> int
{
  int b = 1;
  const auto f = [&b] {
    AU_TRUSTED("x")
    {
      b = 3;
    }
  };
  const int x = b;
  f();
  return x;
}

struct Me
{
  int n = 0;
  std::string s;

  auto t07() -> int
  {
    const auto f = [this] {
      AU_TRUSTED("x")
      {
        n = 3;
      }
    };
    const int &x = n;
    f();
    return x;
  }

  auto t08() const -> int
  {
    const auto f = [this] {
      AU_TRUSTED("x")
      {
        return n;
      }
    };
    const int &x = n;
    return x + f();
  }
};

auto t09() -> int
{
  const int b = 1;
  const auto f = [&b] {
    AU_TRUSTED("x")
    {
      return b;
    }
  };
  const int &x = b;
  return f() + x;
}

auto t10(const std::string &b) -> std::size_t
{
  const auto f = [&b] {
    AU_TRUSTED("x")
    {
      return b.size();
    }
  };
  const auto &x = b;
  return f() + x.size();
}

AU_TRUSTED("x") auto t11() -> int
{
  return 1;
}

auto t12() -> std::size_t
{
  std::string b;
  const auto f = [&b](std::string k) {
    AU_TRUSTED("x")
    {
      b = k;
    }
  };
  const auto &x = b;
  f("1");
  return x.size();
}

auto t13() -> std::size_t
{
  std::string b;
  const auto f = [&b](auto k) {
    AU_TRUSTED("x")
    {
      b = k;
    }
  };
  const auto &x = b;
  f("1");
  return x.size();
}

auto t14() -> std::size_t
{
  std::string b;
  std::string_view v;
  const auto f = [&v](const std::string &k) {
    AU_TRUSTED("x")
    {
      v = k;
    }
  };
  {
    const std::string t = "t";
    f(t);
  }
  return v.size() + b.size();
}

auto t15() -> int
{
  int b = 1;
  const auto f = [&b] {
    AU_TRUSTED("x")
    {
      b = 3;
    }
  };
  const auto g = f;
  g();
  f();
  return b;
}
