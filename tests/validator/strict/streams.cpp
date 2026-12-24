// Correct programs with streams. None of them may be reported.
#include <auxid/validator.hpp>
#include <algorithm>
#include <filesystem>
#include <fstream>
#include <functional>
#include <iomanip>
#include <iostream>
#include <iterator>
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

template<typename F> AU_TRUSTED("the thread owns f") auto start(AU_NEEDS_SEND F AU_IN(static) f) -> void
{
  f();
}

class Log
{
  std::ofstream m_out;
  unsigned m_n = 0;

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

auto a01() -> string
{
  std::ostringstream o;
  o << 1 << "a" << string("b") << 2.5 << 'c' << true << P();
  return o.str();
}

auto a02() -> void
{
  std::cout << "hi " << 3 << std::endl;
  std::cerr << "x\n";
  std::cout.flush();
  std::clog << std::flush;
}

auto a03(std::istream &in) -> vector<string>
{
  vector<string> v;
  string line;
  while (std::getline(in, line))
    v.push_back(line);
  return v;
}

auto a04(const string &s) -> int
{
  std::istringstream in(s);
  int n = 0;
  if (!(in >> n))
    return -1;
  return n;
}

auto a05(const string &path) -> bool
{
  std::ifstream f(path);
  if (!f)
    return false;
  string w;
  f >> w;
  f.close();
  return f.good() && !w.empty();
}

auto a06(const string &path) -> void
{
  std::ofstream f(path.c_str(), std::ios::app);
  f << "x" << P() << '\n';
  if (f.fail())
    std::cerr << "bad";
}

auto a07(const std::filesystem::path &p) -> bool
{
  std::ofstream f(p);
  f << p;
  return f.is_open();
}

auto a08() -> void
{
  std::ostringstream o;
  W w{o};
  w.line("a");
  w.line("b");
  o << 1;
}

auto a10(unique_ptr<std::ostream> o) -> void
{
  if (o)
    *o << 1 << "a";
}

auto a11() -> unique_ptr<std::ostream>
{
  return std::make_unique<std::ofstream>("a.txt");
}

auto a12(std::istream &in) -> int
{
  P p;
  in >> p;
  int c = in.get();
  in.ignore(10, '\n');
  if (in.eof())
    return 0;
  return p.x + c + in.peek();
}

auto a13(vector<int> &v, std::istream &in) -> void
{
  if (!v.empty())
    in >> v[0];
}

auto a14() -> void
{
  std::stringstream s;
  s << 1;
  int n = 0;
  s >> n;
  s.str("abc");
  s.clear();
  s.seekg(0);
}

auto a36(std::ostringstream o) -> string
{
  std::ostringstream p;
  p = std::move(o);
  return p.str();
}

auto a39(std::istream &in, vector<string> &v) -> void
{
  for (auto &s : v)
  {
    in >> s;
  }
}

auto a47(std::ostream &o, const vector<int> &v) -> void
{
  for (const int x : v)
    o << x << ", ";
}

auto a49(std::ofstream &f) -> std::ostream &
{
  return f << "a" << std::endl;
}

auto a50(std::ofstream &f) -> void
{
  std::ostream &o = f;
  o << 1;
  f << 2;
}

auto b01() -> void
{
  start([] { std::cout << "a" << 1 << '\n'; });
}

auto b05() -> bool
{
  Log l("x");
  l.add("a").add("b");
  return l.ok();
}

auto b06() -> void
{
  Bye b;
}

auto b07() -> string
{
  Mine m;
  m << 1;
  return m.str();
}

auto b08(std::ostream &o, const vector<Num> &v) -> void
{
  for (const auto &n : v)
    o << n << '\n';
}

auto b11(std::optional<std::ofstream> &f) -> void
{
  if (f)
    *f << 1;
}

auto b16(const std::ostringstream &o) -> string
{
  return o.str();
}

auto b17(std::istream &a, std::ostream &b) -> void
{
  string s;
  while (a >> s)
    b << s;
}

auto b18(std::istream &a) -> int
{
  int n = 0;
  int t = 0;
  while (a >> n)
    t = n;
  return t;
}

auto b21(std::istream &a, std::ostringstream &o) -> void
{
  std::ostream &r = o;
  {
    std::ostringstream p;
    r << p.str();
  }
  r << 1;
}

auto b25(std::stringstream &f) -> void
{
  f.seekg(0);
  f.seekp(0, std::ios::end);
  f.seekg(1, std::ios::beg);
}

auto b28(bool c, std::ostream &o) -> void
{
  std::ostream &r = c ? std::cout : o;
  r << 1;
}

auto b34(std::ofstream &f) -> void
{
  f.open("a", std::ios::in | std::ios::out);
  f.close();
}
