// Streams in lambdas, threads, containers and casts.
#include <auxid/validator.hpp>
#include <fstream>
#include <functional>
#include <iostream>
#include <iterator>
#include <algorithm>
#include <memory>
#include <optional>
#include <sstream>
#include <string>
#include <string_view>
#include <vector>
AU_PROFILE(strict);
using std::string;
using std::string_view;
using std::unique_ptr;
using std::vector;

template<typename F> AU_TRUSTED("the thread owns f") auto start(AU_NEEDS_SEND F AU_IN(static) f) -> void
{
  f();
}

class Log
{
  std::ofstream m_out;
  int m_n = 0;

  public:
  explicit Log(const string &p) : m_out(p)
  {
  }

  auto add(string_view s) -> Log &
  {
    m_out << s << m_n++;
    return *this;
  }

  auto ok() const -> bool
  {
    return m_out.good();
  }
};

class Quiet
{
  unique_ptr<std::ostream> m_out;

  public:
  explicit Quiet(unique_ptr<std::ostream> o) : m_out(std::move(o))
  {
  }

  auto add(int n) -> void
  {
    if (m_out)
      *m_out << n;
  }

  auto bad(int n) -> void
  {
    *m_out << n;
  }
};

struct Bye
{
  ~Bye()
  {
    std::cout << "bye\n";
  }
};

struct Mine : std::ostringstream
{
  int n = 0;
};

struct Num
{
  int v = 0;
};

auto operator<<(std::ostream &o, const Num &n) -> std::ostream &
{
  std::ostringstream x;
  x << n.v;
  return o << x.str();
}

auto manip(std::ostream &o) -> std::ostream &
{
  return o << "m";
}

auto t02(std::ofstream f) -> void
{
  start([g = std::move(f)]() mutable { g << 1; });
}

auto t03(std::ostream &o) -> void
{
  start([&o] { o << 1; });
}

auto t04() -> void
{
  static std::ostringstream o;
  o << 1;
}

auto t09(std::ostream &o) -> void
{
  o << manip;
}

auto t10(std::ostream &o, const vector<int> &v) -> void
{
  std::copy(v.begin(), v.end(), std::ostream_iterator<int>(o, " "));
}

auto t12(std::optional<std::ofstream> &f) -> void
{
  if (f)
    *f << (f.reset(), 1);
}

auto t13(vector<std::ostringstream> &v) -> void
{
  if (!v.empty())
    v[0] << (v.clear(), 1);
}

auto t14(vector<std::ostringstream> &v) -> void
{
  if (!v.empty())
  {
    std::ostream &o = v[0];
    v.clear();
    o << 1;
  }
}

auto t19(std::istream &a) -> vector<string>
{
  vector<string> v;
  string s;
  while (std::getline(a, s, ',').good())
    v.push_back(std::move(s));
  return v;
}

auto t20(std::ostringstream a, std::ostringstream b) -> void
{
  std::swap(a, b);
}

auto t22(std::ostringstream &o) -> std::ostream &
{
  std::ostringstream p;
  std::ostream &r = p;
  return r << 1;
}

auto t23(std::istream &in, string &s, const string &t) -> std::istream &
{
  return std::getline(in, s);
}

auto t24(std::ifstream &f) -> string
{
  std::ostringstream o;
  o << f.rdbuf();
  return o.str();
}

auto t26(std::ostream &o) -> void
{
  std::invoke([](std::ostream &p) { p << 1; }, o);
}

auto t27() -> std::function<void()>
{
  std::ostringstream o;
  return [&o] { o << 1; };
}

auto t29(std::ostream &o) -> void
{
  dynamic_cast<std::ofstream &>(o).close();
}

auto t30(std::ostream &o) -> void
{
  static_cast<std::ofstream &>(o).close();
}

auto t31(string s) -> void
{
  std::ostringstream o(std::move(s));
  o << s;
}

auto t32(std::ofstream &f, const char *p) -> void
{
  f.open(p);
}

auto t33(const char *p) -> void
{
  std::ofstream f(p, std::ios::app);
}
