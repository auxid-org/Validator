// Streams: std::cout is shared by all threads, and a stream may be gone or changed.
#include <auxid/validator.hpp>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <memory>
#include <sstream>
#include <string>
#include <string_view>
#include <vector>
AU_PROFILE(strict);
using std::string;
using std::string_view;
using std::unique_ptr;
using std::vector;

struct P
{
  int x = 0;
  string name;
};

auto operator<<(std::ostream &o, const P &p) -> std::ostream &
{
  return o << p.x << ' ' << p.name << "!\n";
}

auto operator>>(std::istream &AU_IN(a) i, P &p) -> std::istream &AU_IN(a)
{
  return i >> p.x >> p.name;
}

struct AU_LIFETIME(a) W
{
  std::ostream &AU_IN(a) out;

  auto line(string_view s) -> void
  {
    out << s << std::endl;
  }
};

auto t09() -> void
{
  std::ostringstream o;
  W w{o};
  o << 1;
  w.line("b");
}

auto t15() -> void
{
  std::cout << std::hex << 1;
}

auto t16() -> void
{
  std::cout << std::setw(4) << 1;
}

auto t17(std::ostream &o) -> void
{
  o.width(4);
}

auto t18(std::ostream &o) -> bool
{
  return o.good();
}

auto t19() -> void
{
  std::cout.rdbuf(nullptr);
}

auto t20(std::ostream &o) -> void
{
  o << static_cast<const char *>(nullptr);
}

auto t21(std::ostream &o, const char *p) -> void
{
  o << p;
}

auto t22() -> int
{
  int n = 0;
  std::cin >> n;
  return n;
}

auto t23(std::istream &in) -> void
{
  char b[4] = {};
  in.read(b, 100);
}

auto t24(std::istream &in) -> void
{
  char b[4] = {};
  in.getline(b, 100);
}

auto t25() -> string
{
  std::istringstream in("abc");
  string s = "long enough to be on the heap for sure";
  string_view v = s;
  in >> s;
  return string(v);
}

auto t26(std::istream &in) -> string
{
  string s = "long enough to be on the heap for sure";
  const char &c = s[0];
  std::getline(in, s);
  return string(1, c);
}

auto t27() -> std::size_t
{
  std::ostream *p = nullptr;
  {
    std::ostringstream o;
    p = &(o << 1);
  }
  *p << 2;
  return 0;
}

auto t28() -> std::ostream &
{
  std::ostringstream o;
  return o << 1;
}

auto t29() -> std::ostream &
{
  return std::ostringstream().flush();
}

auto t30() -> void
{
  std::ios::sync_with_stdio(false);
}

auto t31(std::ofstream &f) -> void
{
  f.exceptions(std::ios::badbit);
}

auto t32(std::ofstream &f, std::ostream &o) -> void
{
  f.tie(&o);
}

auto t33(std::ostream &o) -> void
{
  std::ostream p(o.rdbuf());
  p << 1;
}

auto t34(const std::ostringstream &o) -> void
{
  const_cast<std::ostringstream &>(o) << 1;
}

auto t35(std::ostringstream o) -> string
{
  std::ostringstream p = std::move(o);
  o << 1;
  return p.str();
}

auto t37(std::ostringstream &o) -> std::size_t
{
  const string_view v = o.view();
  o << "more";
  return v.size();
}

auto t38(std::ostringstream &o) -> std::size_t
{
  const string_view v = o.str();
  return v.size();
}

auto t40(std::istream &in, vector<string> &v) -> void
{
  for (auto &s : v)
  {
    v.clear();
    in >> s;
  }
}

auto t41() -> void
{
  std::cout.setf(std::ios::hex);
}

auto t42(std::ostream &o) -> void
{
  std::hex(o);
}

auto t43() -> std::ostream &
{
  return std::cout;
}

auto t44(int n) -> string
{
  return (std::ostringstream() << n).str();
}

auto t45(std::istream &in) -> int
{
  int n;
  in >> n;
  return n;
}

auto t46(std::ostream &o, unique_ptr<int> p) -> void
{
  o << p.get();
}

auto t48(std::istream &in) -> void
{
  std::ostringstream o;
  o << in.rdbuf();
}

auto t51(std::ofstream &f) -> void
{
  std::ostream &o = f;
  f << 2;
  o << 1;
}
