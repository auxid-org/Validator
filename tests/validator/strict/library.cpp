#include <auxid/validator.hpp>
#include <algorithm>
#include <array>
#include <atomic>
#include <bit>
#include <bitset>
#include <chrono>
#include <cmath>
#include <filesystem>
#include <functional>
#include <limits>
#include <forward_list>
#include <memory>
#include <mutex>
#include <numeric>
#include <optional>
#include <random>
#include <string>
#include <string_view>
#include <system_error>
#include <thread>
#include <tuple>
#include <type_traits>
#include <utility>
#include <vector>

// Library functions without a rule of their own. Their code is trusted, and what they do with borrows is assumed
// to be the worst that their types allow.
AU_PROFILE(strict);
namespace fs = std::filesystem;

auto lng() -> std::string
{
  return "tttttttttttttttttttttttttttttttttttttttt";
}

namespace fine
{
  auto a(unsigned x) -> int
  {
    return std::popcount(x) + std::countr_zero(x) + static_cast<int>(std::rotl(x, 3));
  }

  auto b(float f) -> unsigned
  {
    return std::bit_cast<unsigned>(f);
  }

  auto c() -> int
  {
    return std::is_same<int, long>::value ? 1 : std::numeric_limits<int>::max();
  }

  auto d(std::atomic<int> &n) -> int
  {
    n.store(3, std::memory_order_release);
    n.fetch_add(1);
    ++n;
    int e = 3;
    n.compare_exchange_strong(e, 4);
    n = 5;
    return n.load(std::memory_order_acquire) + n;
  }

  auto e(const std::string &s) -> std::string
  {
    fs::path p = s;
    p /= "x";
    p = p / "y";
    const fs::path q = p.parent_path();
    return q.string() + p.string() + "a";
  }

  auto f() -> int
  {
    std::tuple<int, std::string> t{1, "a"};
    std::get<0>(t) = 4;
    return 0;
  }

  auto g() -> int
  {
    std::tuple<int, std::string> t(1, "a");
    std::get<0>(t) = 4;
    std::get<1>(t) = "abc";
    return std::get<0>(t) + static_cast<int>(std::get<1>(t).size());
  }

  auto h() -> std::chrono::steady_clock::rep
  {
    const auto t = std::chrono::steady_clock::now();
    return (std::chrono::steady_clock::now() - t).count();
  }

  auto i() -> int
  {
    std::array<int, 3> v{1, 2, 3};
    v[1] = 4;
    int s = 0;
    for (const int x : v)
      s += x;
    return s + v.front() + static_cast<int>(v.size());
  }

  auto j() -> int
  {
    int x = 1;
    int y = 2;
    std::swap(x, y);
    return std::exchange(x, 5) + y;
  }

  auto k(std::vector<int> &v, std::vector<int> &w) -> void
  {
    std::swap(v, w);
    v.swap(w);
    v.shrink_to_fit();
  }

  auto l(std::string &s) -> std::string
  {
    s.insert(0, "abc");
    s.replace(0, 1, "z");
    return std::to_string(3) + s;
  }

  auto m(const fs::path &p) -> bool
  {
    std::error_code ec;
    return fs::exists(p, ec) && !ec;
  }

  auto n(const std::string &s) -> std::string_view
  {
    std::tuple<std::string_view, int> t(s, 1);
    return std::get<0>(t);
  }

  struct U
  {
    std::string s;
    std::atomic<int> n{0};
    std::array<int, 2> a{};
    std::tuple<int, int> t{1, 2};
  };

  auto o() -> int
  {
    U u{};
    u.n.fetch_add(2);
    u.a[1] = 3;
    return u.n + u.a[1];
  }

  auto q(std::unique_ptr<int> p) -> std::unique_ptr<int>
  {
    return std::exchange(p, nullptr);
  }

  auto r(std::string s, const fs::path &p) -> bool
  {
    return p.filename() == s && p.extension() == ".txt" && p < fs::path("a");
  }

  auto t(const std::array<std::string, 2> &v) -> const std::string &
  {
    return v[0];
  }
} // namespace fine

namespace wrong
{
  auto a() -> char
  {
    std::tuple<std::string_view, int> t("a", 1); // expect: unknown-library
    {
      std::string s = lng();
      std::get<0>(t) = s;
    }
    return std::get<0>(t)[0]; // expect: dangling-borrow
  }

  auto b() -> char
  {
    std::string_view v = "a";
    {
      std::tuple<std::string, int> t(lng(), 1);
      v = std::get<0>(t);
    }
    return v[0]; // expect: dangling-borrow
  }

  auto c() -> int
  {
    std::tuple<std::vector<int>, int> t(std::vector<int>(1), 1);
    const int &r = std::get<0>(t)[0];
    std::get<0>(t).push_back(2);
    return r; // expect: invalidated-borrow
  }

  auto d() -> const fs::path::string_type &
  {
    const fs::path p = "a";
    return p.native(); // expect: dangling-borrow
  }

  auto e() -> fs::path::value_type
  {
    fs::path p = "aa";
    const fs::path::string_type &r = p.native();
    p = "bbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbb";
    return r[0]; // expect: invalidated-borrow
  }

  auto f() -> fs::path::value_type
  {
    fs::path p = "aa";
    const fs::path::string_type &r = p.native();
    p /= "bbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbb";
    return r[0]; // expect: invalidated-borrow
  }

  auto g(bool x) -> bool
  {
    return std::bit_cast<bool>(static_cast<unsigned char>(x ? 1 : 7)); // expect: unknown-library
  }

  auto h(std::atomic<int> &n) -> int
  {
    return n.load(std::memory_order_release); // expect: unknown-library
  }

  auto j(std::vector<int> v) -> int
  {
    return *std::max_element(v.begin(), v.end()); // expect: unknown-library
  }

  auto k() -> int
  {
    std::mutex m; // expect: unknown-library
    m.lock(); // expect: unknown-library
    m.lock(); // expect: unknown-library
    return 0;
  }

  auto l() -> int
  {
    std::string s = lng();
    std::function<int()> z = [&s] { return static_cast<int>(s.size()); }; // expect: unknown-library
    return z(); // expect: unknown-library
  }

  auto m() -> int
  {
    std::weak_ptr<int> p = std::make_shared<int>(1); // expect: unknown-library
    return p.expired() ? 0 : 1; // expect: unknown-library
  }

  auto n() -> int
  {
    std::array<std::string_view, 2> t{};
    {
      std::string s = lng();
      t[0] = s;
    }
    return t[0][0]; // expect: dangling-borrow
  }

  auto o() -> int
  {
    std::array<std::string_view, 1> t{lng()};
    return t[0][0]; // expect: dangling-borrow
  }

  auto p() -> int
  {
    std::array<int, 3> v; // expect: uninitialized
    return v[0];
  }

  auto q() -> int
  {
    std::vector<int> x(1);
    std::vector<int> y(2);
    const int &r = x[0];
    std::swap(x, y);
    return r; // expect: invalidated-borrow
  }

  auto r() -> int
  {
    std::string_view x = "a";
    std::string_view o = "b";
    {
      std::string s = lng();
      std::string_view y = s;
      std::swap(x, y);
    }
    return x[0]; // expect: dangling-borrow
  }

  auto s() -> int
  {
    std::string_view x = "a";
    {
      std::string s = lng();
      std::exchange(x, std::string_view(s));
    }
    return x[0]; // expect: dangling-borrow
  }

  auto t() -> int
  {
    std::vector<int> x(1);
    std::swap(x, x); // expect: conflicting-borrow
    return 0;
  }

  auto u() -> int
  {
    auto z = std::ref(*std::make_unique<int>(1)); // expect: unknown-library
    return z.get(); // expect: unknown-library
  }

  auto v() -> int
  {
    std::bitset<4> z; // expect: unknown-library
    return z[7]; // expect: unknown-library
  }

  auto w(const std::string &s) -> int
  {
    std::optional<std::string> z;
    z.emplace(s.c_str(), 100); // expect: unknown-library
    return 0;
  }

  auto x() -> int
  {
    auto t = std::make_tuple(std::make_unique<int>(1), 2);
    auto z = std::move(std::get<0>(t));
    return *std::get<0>(t); // expect: maybe-empty expect: use-after-move
  }

  auto y(const std::string &s) -> std::string
  {
    return s + s.c_str();
  }

  auto z(const char *s) -> std::string
  {
    return lng() + s; // expect: unknown-library
  }

  struct B
  {
    int x = 1;
  };

  struct D : B
  {
    std::string s;
  };

  auto aa() -> int
  {
    std::tuple<std::unique_ptr<B>> t(std::make_unique<D>()); // expect: unknown-library
    return 0;
  }

  struct AU_LIFETIME(a) V
  {
    std::string_view AU_IN(a) v;

    V(const std::string &AU_IN(a) s) : v(s)
    {
    }
  };

  auto ab() -> int
  {
    std::tuple<V, int> t(lng(), 1); // expect: unknown-library
    return std::get<0>(t).v[0];
  }

  auto ac() -> int
  {
    std::tuple<V, int> t(V(lng()), 1);
    return std::get<0>(t).v[0]; // expect: dangling-borrow
  }

  auto ad(const std::unique_ptr<int> &p) -> int *
  {
    return p.get(); // expect: unknown-library
  }

  auto ae() -> std::string_view
  {
    std::pair<int, std::string> t(1, lng());
    return std::get<1>(t); // expect: dangling-borrow
  }

  auto af() -> int
  {
    std::tuple<int, int> t(1, 2);
    int &r = std::get<0>(t);
    const int &q = std::get<0>(t);
    r = 3; // expect: invalidated-borrow
    return q;
  }

  auto ag() -> int
  {
    std::chrono::milliseconds t; // expect: uninitialized
    return static_cast<int>(t.count());
  }

  auto ah() -> int
  {
    std::uniform_int_distribution<int> t(5, 1); // expect: unknown-library
    return 0;
  }

  auto ai() -> int
  {
    std::tuple<int, std::unique_ptr<int>> t;
    return *std::get<1>(t); // expect: maybe-empty
  }

  auto aj() -> char
  {
    std::string s = lng();
    const std::string &r = s;
    s.insert(0, "abcabcabcabcabcabcabcabcabcabcabcabcabcabc");
    return r[0]; // expect: invalidated-borrow
  }

  auto ak() -> int
  {
    std::array<std::string_view, 2> t{};
    {
      std::string s = lng();
      t.fill(s);
    }
    return t[0][0]; // expect: dangling-borrow
  }

  auto al() -> int
  {
    std::atomic<const std::string *> t{nullptr}; // expect: unknown-library
    {
      std::string s = lng();
      t.store(&s); // expect: unknown-library
    }
    return t.load() == nullptr;
  }

  auto am() -> int
  {
    std::reference_wrapper<int> q = *std::make_unique<int>(3); // expect: unknown-library
    return q; // expect: unknown-library
  }

  auto an(const std::vector<int> &v) -> int
  {
    return std::reduce(v.begin(), v.end(), 0); // expect: unknown-library
  }

  auto ao() -> int
  {
    std::lock_guard<std::mutex> *l = nullptr; // expect: unknown-library
    return l == nullptr;
  }

  auto ap() -> int
  {
    std::forward_list<int> t; // expect: unknown-library
    return t.front(); // expect: unknown-library
  }

  auto aq() -> int
  {
    std::array<int, 3> t{1, 2, 3};
    int s = 0;
    for (int &x : t) // expect: invalidated-borrow
    {
      t.fill(0);
      s += x;
    }
    return s;
  }

  auto ar() -> int
  {
    std::tuple<std::string_view, int> t("a", 1); // expect: unknown-library
    auto f = [&t](const std::string &s) { std::get<0>(t) = s; };
    f(lng());
    return std::get<0>(t)[0]; // expect: conflicting-borrow expect: copied-lambda expect: dangling-borrow
  }
} // namespace wrong

namespace kept
{
  auto a() -> std::string
  {
    std::string s = "a";
    s.insert(0, "abc", 100); // expect: unknown-library
    return s;
  }

  struct Cat : std::error_category // expect: unknown-library
  {
    auto name() const noexcept -> const char * override
    {
      return "a";
    }

    auto message(int) const -> std::string override
    {
      return "b";
    }
  };

  auto b() -> std::string
  {
    std::error_code e;
    {
      Cat k{}; // expect: unknown-library
      e = std::error_code(1, k); // expect: unknown-library
    }
    return e.message();
  }

  struct Conv
  {
    std::string s;

    operator std::string_view() const
    {
      return s;
    }
  };

  auto c() -> int
  {
    std::tuple<std::string_view, int> t(Conv{lng()}, 1); // expect: unknown-library
    return std::get<0>(t)[0];
  }

  struct AU_LIFETIME(a) H
  {
    std::tuple<std::string_view, int> AU_IN(a) t;
  };

  auto d() -> int
  {
    H h{{"a", 1}}; // expect: unknown-library
    {
      std::string s = lng();
      std::get<0>(h.t) = s;
    }
    return std::get<0>(h.t)[0]; // expect: dangling-borrow
  }

  auto e(H &h, const std::string &s) -> void
  {
    std::get<0>(h.t) = s;
  } // expect: lifetime-mismatch

  struct Bad
  {
    std::tuple<std::string_view, int> t; // expect: missing-lifetime
  };

  auto f(std::string_view s) -> std::tuple<std::string_view, int>
  {
    return {s, 1};
  }

  auto g() -> int
  {
    return std::get<0>(f(lng()))[0]; // expect: unknown-library
  }

  auto h() -> int
  {
    const auto t = f(lng());
    return std::get<0>(t)[0]; // expect: dangling-borrow
  }

  auto i() -> int
  {
    std::array<std::vector<int>, 2> v{};
    v[0].push_back(1);
    const int &r = v[0][0];
    v[1].push_back(2);
    v[0].push_back(3);
    return r; // expect: invalidated-borrow
  }

  auto j() -> int
  {
    std::array<std::vector<int>, 2> v{};
    const auto &r = v[0];
    auto w = std::move(v);
    return static_cast<int>(r.size()); // expect: invalidated-borrow
  }

  auto k() -> int
  {
    std::array<int, 2> v{};
    auto w = std::move(v);
    return v[0]; // expect: use-after-move
  }

  auto l() -> int
  {
    std::tuple<std::string, int> t(lng(), 1);
    auto s = std::move(t);
    return static_cast<int>(std::get<0>(t).size()); // expect: use-after-move
  }

  auto m(fs::path &p) -> const fs::path::string_type &
  {
    return p.native();
  }

  auto n() -> int
  {
    fs::path p = lng();
    const fs::path::string_type &r = m(p);
    p.clear();
    return r[0]; // expect: invalidated-borrow
  }

  auto o() -> int
  {
    const fs::path::string_type &r = fs::path("a").native();
    return r[0]; // expect: dangling-borrow
  }

  auto q() -> int
  {
    const fs::path::value_type *c = nullptr;
    {
      fs::path p = lng();
      c = p.c_str();
    }
    return c == nullptr; // expect: dangling-borrow
  }

  auto r() -> int
  {
    std::vector<fs::path> v(1);
    const fs::path &p = v[0];
    v.push_back("a");
    return static_cast<int>(p.native().size()); // expect: invalidated-borrow
  }

  auto s() -> int
  {
    std::optional<std::tuple<std::string_view, int>> t;
    {
      std::string s = lng();
      t = std::tuple<std::string_view, int>(s, 1);
    }
    return t.has_value() ? std::get<0>(*t)[0] : 0; // expect: dangling-borrow
  }

  auto t() -> int
  {
    std::string a = lng();
    std::string b = "b";
    std::tuple<std::string_view, int> x(a, 1);
    std::tuple<std::string_view, int> y(b, 1);
    std::swap(x, y);
    a = "zz";
    return std::get<0>(y)[0]; // expect: invalidated-borrow
  }

  auto u(const std::array<int, 3> &v) -> int
  {
    const_cast<int &>(v[0]) = 1; // expect: banned
    return 0;
  }

  auto w() -> int
  {
    std::array<int, 3> v{1, 2, 3};
    const int &r = v[0];
    v[0] = 2;
    return r; // expect: invalidated-borrow
  }

  auto x() -> int
  {
    std::array<int, 3> v{1, 2, 3};
    int &p = v[0];
    int &q = v[0];
    q = 1;
    return p; // expect: invalidated-borrow
  }

  auto y() -> int
  {
    auto t = std::make_tuple(lng(), std::string_view(lng()));
    return std::get<1>(t)[0]; // expect: dangling-borrow
  }

  auto z() -> int
  {
    auto t = std::tuple_cat(std::make_tuple(std::string_view(lng())), std::make_tuple(1));
    return std::get<0>(t)[0]; // expect: dangling-borrow
  }

  template<class T> auto keep(const T &x) -> std::tuple<T, int> // expect: missing-lifetime
  {
    return std::tuple<T, int>(x, 1);
  }

  auto aa() -> int
  {
    auto t = keep(std::string_view(lng())); // expect: missing-lifetime
    return std::get<0>(t)[0];
  }

  auto ab() -> int
  {
    std::atomic<std::string_view> t{"a"};
    {
      std::string s = lng();
      t.store(s);
    }
    return t.load()[0]; // expect: dangling-borrow
  }

  auto ac() -> int
  {
    std::array<std::unique_ptr<int>, 2> t{};
    return *t[0]; // expect: maybe-empty
  }

  auto ad() -> int
  {
    std::array<std::unique_ptr<int>, 2> t{};
    const auto &p = t[0];
    if (p)
    {
      t[0].reset();
      return *p; // expect: invalidated-borrow
    }
    return 0;
  }

  auto ae() -> std::string_view
  {
    std::array<std::string, 1> t{lng()};
    return t[0]; // expect: dangling-borrow
  }

  auto af() -> int
  {
    std::array<std::array<std::string_view, 1>, 1> t{};
    {
      std::string s = lng();
      t[0][0] = s;
    }
    return t[0][0][0]; // expect: dangling-borrow
  }
} // namespace kept

namespace pointers
{
  auto a(const char *c) -> bool
  {
    std::optional<fs::path> o(c); // expect: raw-pointer
    return o.has_value();
  }

  auto b(const char *c) -> int
  {
    std::pair<fs::path, int> o(c, 1); // expect: raw-pointer
    return o.second;
  }

  auto c() -> int
  {
    auto p = std::make_unique_for_overwrite<int>(); // expect: unknown-library
    if (p)
      return *p;
    return 0;
  }

  auto d(const char *c) -> bool
  {
    std::optional<std::string> o(std::in_place, c, 100); // expect: raw-pointer expect: unknown-library
    return o.has_value();
  }

  auto e(const char *c) -> bool
  {
    std::optional<fs::path> o;
    o = c; // expect: raw-pointer
    return o.has_value();
  }

  auto f(const char *c) -> bool
  {
    std::optional<std::tuple<const char *, int>> o;
    std::optional<std::tuple<std::string, int>> q(o); // expect: raw-pointer expect: unsupported
    return q.has_value();
  }

  auto g(const char *c) -> bool
  {
    const std::tuple<const char *, int> t{};
    std::tuple<std::string, int> q(t); // expect: unknown-library
    return true;
  }

  auto h(const char *c) -> bool
  {
    std::vector<fs::path> v;
    v.push_back(c); // expect: unknown-library
    return v.empty();
  }

  auto i(const char *c) -> bool
  {
    fs::path p;
    p = c; // expect: unknown-library
    return p.empty();
  }

  auto j(const char *c, const fs::path &p) -> bool
  {
    return p == c; // expect: unknown-library
  }
} // namespace pointers

// A class that is only declared here has nothing to look into, also where elements are moved.
namespace only_declared
{
  struct Hidden;

  struct Record
  {
    std::shared_ptr<Hidden> hidden;
    int order{0};
  };

  auto swapped(std::vector<Record> a, std::vector<Record> b) -> std::size_t
  {
    std::swap(a, b);
    std::sort(a.begin(), a.end(), [](const Record &x, const Record &y) { return x.order < y.order; });
    return a.size();
  }
} // namespace only_declared
