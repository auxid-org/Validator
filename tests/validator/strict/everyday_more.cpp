#include <auxid/validator.hpp>
#include <algorithm>
#include <array>
#include <charconv>
#include <deque>
#include <map>
#include <numeric>
#include <queue>
#include <ranges>
#include <stack>
#include <string>
#include <string_view>
#include <variant>
#include <vector>

// Algorithms for a whole container, more types of the library, and indexes into arrays.
AU_PROFILE(strict);

struct P
{
  int id;
  std::string name;
  double w;
};

namespace good
{
auto g01(std::vector<P> &v) -> void { std::ranges::sort(v, {}, &P::id); std::ranges::sort(v, std::ranges::greater{}, &P::name); std::ranges::sort(v, [](const P &a, const P &b) { return a.id < b.id; }); std::ranges::reverse(v); }
auto g02(std::vector<int> &v) -> int { std::sort(v.begin(), v.end(), std::greater<>()); std::ranges::fill(v, 1); const auto it = std::ranges::find(v, 3); return it != v.end() ? *it : 0; }
auto g03(const std::vector<P> &v) -> bool { return std::ranges::any_of(v, [](const P &p) { return p.id == 0; }) && std::ranges::count_if(v, [](const P &p) { return p.id == 1; }) > 1; }
auto g04(const std::vector<int> &v) -> double { return std::accumulate(v.begin(), v.end(), 0.0) + std::accumulate(v.begin(), v.end(), 1, [](int a, int b) { return a * b; }); }
auto g05(const std::vector<P> &v) -> std::string { return std::accumulate(v.begin(), v.end(), std::string(), [](std::string s, const P &p) { return s + p.name; }); }
auto g06(const std::vector<P> &v) -> std::vector<std::string> { std::vector<std::string> o; std::transform(v.begin(), v.end(), std::back_inserter(o), [](const P &p) { return p.name; }); std::ranges::transform(v, std::back_inserter(o), [](const P &p) { return p.name; }); return o; }
auto g07(const std::vector<P> &v) -> std::vector<P> { std::vector<P> o; std::copy_if(v.begin(), v.end(), std::back_inserter(o), [](const P &p) { return p.id > 0; }); o.insert(o.end(), v.begin(), v.end()); o.insert(o.begin(), v[0]); return o; }
auto g08(std::variant<int, std::string> &v) -> std::string { v = 3; v = std::string("a"); return std::holds_alternative<int>(v) ? "int" : std::get<std::string>(v); }
auto g09() -> int { std::queue<int> q; q.push(1); std::stack<int> s; s.push(2); std::deque<int> d; d.push_back(1); d.push_front(2); d[1] = 4; int n = 0; for (const int x : d) n += x; while (!q.empty()) { n += q.front(); q.pop(); } n += s.top(); s.pop(); return n; }
auto g10(std::map<int, std::string> &m) -> std::size_t { std::size_t n = 0; for (const auto &s : m | std::views::values) n += s.size(); for (auto &s : m | std::views::values) s = "x"; for (const int k : std::views::keys(m)) n += static_cast<std::size_t>(k); return n; }
auto g11(const std::string &s) -> int { int n = 0; if (std::from_chars(s.data(), s.data() + s.size(), n, 16).ec != std::errc()) return -1; return n; }
auto g12(std::size_t i) -> int { int t[4] = {}; t[i] = 1; int m[2][3] = {}; m[i][i] = 3; return t[i] + m[1][i]; }
auto g13(const std::vector<std::string> &a, const std::vector<std::string> &b) -> bool { return std::ranges::equal(a, b); }
auto g14(const std::vector<P> &v) -> double { const auto it = std::ranges::max_element(v, {}, &P::w); return it != v.end() ? it->w : 0; }
auto by_reference(int (&t)[4], std::size_t i) -> int { return t[i]; }
} // namespace good

namespace bad
{
auto h01(std::vector<P> &v) -> void { std::ranges::sort(v, {}, &P::w); } // expect: unknown-library
auto h02(std::vector<P> &v) -> void { std::ranges::sort(v, [](const P &a, const P &b) { return a.id <= b.id; }); } // expect: unknown-library
auto h03(std::vector<double> &v) -> void { std::ranges::sort(v); } // expect: unknown-library
auto h04(std::vector<double> &v) -> void { std::sort(v.begin(), v.end(), std::greater<>()); } // expect: unknown-library
auto h05(std::vector<int> &v) -> int { const int &r = v[0]; std::ranges::sort(v); return r; } // expect: invalidated-borrow
auto h06(std::vector<int> &v) -> void { std::copy(v.begin(), v.end(), std::back_inserter(v)); } // expect: conflicting-borrow
auto h07(std::vector<int> &v) -> void { std::ranges::copy(v, std::back_inserter(v)); } // expect: conflicting-borrow
auto h08(const std::vector<int> &v, std::vector<int> &o) -> void { std::copy(v.begin(), v.end(), o.begin()); } // expect: unknown-library
auto h09(const std::vector<int> &v, std::vector<int> &o) -> void { std::transform(v.begin(), v.end(), o.begin(), [](int x) { return x; }); } // expect: unknown-library
auto h10(std::vector<int> &v) -> void { v.insert(v.end(), v.begin(), v.end()); } // expect: invalidated-borrow
auto h11(std::vector<int> &v, std::vector<int> &o) -> void { v.insert(o.begin(), 1); } // expect: unknown-library
auto h12(std::vector<int> &v) -> int { const auto it = v.begin(); v.insert(v.begin(), 1); return it != v.end() ? *it : 0; } // expect: invalidated-borrow
auto h13(std::vector<int> &v) -> void { v.insert(v.begin(), v[0]); } // expect: invalidated-borrow
auto h14(std::vector<int> &v) -> void { for (const int x : v | std::views::reverse) v.push_back(x); } // expect: invalidated-borrow
auto h15(std::vector<int> &v) -> int { int n = 0; for (int &x : std::views::reverse(v)) { n += x; v.clear(); } return n; } // expect: invalidated-borrow
auto h16() -> int { int n = 0; for (const int x : std::vector<int>{1, 2} | std::views::reverse) n += x; return n; } // expect: unsupported
auto h17(std::variant<int, std::string> &v) -> std::size_t { const std::string &s = std::get<std::string>(v); v = 3; return s.size(); } // expect: invalidated-borrow
auto h18(std::string_view s) -> std::variant<int, std::string_view> { const std::string t(s); return std::variant<int, std::string_view>(std::string_view(t)); } // expect: dangling-borrow
auto h19(std::deque<int> &d) -> int { const int &r = d[0]; d.push_back(1); return r; } // expect: invalidated-borrow
auto h20(std::queue<int> &q) -> int { const int &r = q.front(); q.pop(); return r; } // expect: invalidated-borrow
auto h21(std::deque<int> &d) -> int { return *d.begin(); } // expect: unknown-library
auto h22(const std::string &s, const std::string &t) -> int { int n = 0; std::from_chars(s.data(), t.data() + t.size(), n); return n; } // expect: unknown-library
auto h23(const std::string &s) -> int { int n = 0; std::from_chars(s.data(), s.data() + 5, n); return n; } // expect: unknown-library
auto h24(const std::string &s, int b) -> int { int n = 0; std::from_chars(s.data(), s.data() + s.size(), n, b); return n; } // expect: unknown-library
auto h25(const std::string &s) -> bool { int n = 0; return *std::from_chars(s.data(), s.data() + s.size(), n).ptr == 0; } // expect: raw-pointer expect: unknown-library
auto h26(const std::string &s) -> int { int n = 0; const auto r = std::from_chars(s.data(), s.data() + s.size(), n); return n; } // expect: unknown-library
struct T { int a[4]; };
auto h27(const T &t, std::size_t i) -> int { return t.a[i]; } // expect: bounds
auto h28(std::size_t i) -> int { const int t[4] = {}; const int &r = t[i]; return r; } // expect: bounds
auto h29(std::size_t i) -> int { std::string t[4]; return static_cast<int>(t[i].size()); } // expect: bounds
auto h30(std::vector<int> &v) -> int { const auto it = std::ranges::find(v, 3); v.push_back(1); return it != v.end() ? *it : 0; } // expect: invalidated-borrow
auto h31(const std::vector<int> &v) -> int { int n = 0; return std::accumulate(v.begin(), v.end(), 0, [&n](int a, int b) { ++n; return a + b; }) + n; } // expect: unknown-library expect: unsequenced
auto h32(std::vector<int> &v) -> int { return std::accumulate(v.begin(), v.end(), 0, [](int a, int &b) { b = 0; return a; }); } // expect: unknown-library
auto h33(std::vector<std::string> &v) -> void { std::vector<std::string_view> o; std::copy(v.begin(), v.end(), std::back_inserter(o)); } // expect: unknown-library
auto h34(const std::vector<int> &v, std::vector<int> &o) -> bool { return std::equal(v.begin(), v.end(), o.begin()); } // expect: unknown-library
struct W { int n; auto operator==(const W &) const -> bool { return true; } };
auto h35(const std::vector<W> &v, const std::vector<W> &o) -> bool { return std::ranges::equal(v, o); } // expect: unknown-library
auto h36(std::vector<int> &v) -> void { std::ranges::unique(v); const auto r = std::ranges::remove(v, 1); } // expect: unknown-library expect: ignored-result
auto h37(std::vector<int> &v) -> int { const auto r = std::ranges::copy(v, v.begin()); return 1; } // expect: unknown-library
struct Fake { std::vector<int> c; using value_type = int; using reference = int &; using const_reference = const int &; using size_type = std::size_t; auto front() -> int & { return c[0]; } auto back() -> int & { return c[0]; } auto push_back(int x) -> void { c.push_back(x); } auto pop_front() -> void {} auto empty() const -> bool { return false; } };
auto h38() -> int { std::queue<int, Fake> q; q.push(1); return q.front(); } // expect: unknown-library
auto h39(std::vector<int> &v) -> void { std::transform(v.begin(), v.end(), v.begin(), [&v](int x) { return x + v[0]; }); } // expect: conflicting-borrow
auto h40(std::vector<int> &v) -> void { std::ranges::for_each(v, [](int &x) { x = 1; }); } // expect: unknown-library
auto k01(std::vector<std::string> &v) -> std::size_t { std::string s = "a"; v.insert(v.begin(), std::move(s)); return s.size(); } // expect: use-after-move
auto k02(const std::vector<int> &v) -> std::vector<int> { std::vector<int> o; std::transform(v.begin(), v.end(), std::back_inserter(o), [&o](int x) { return x + static_cast<int>(o.size()); }); return o; } // expect: conflicting-borrow
auto k03(std::vector<int> &v) -> void { std::ranges::fill(v, v[0]); } // expect: conflicting-borrow
auto k04(std::deque<int> &d) -> void { for (const int x : d) d.push_back(x); } // expect: invalidated-borrow
auto k05(std::map<int, std::string> &m) -> void { for (auto &s : m | std::views::values) { m.clear(); s = "a"; } } // expect: invalidated-borrow
auto k06(std::map<int, std::string> &m) -> const std::string * { const std::string *p = nullptr; for (const auto &s : m | std::views::values) p = &s; m.clear(); return p; } // expect: invalidated-borrow
auto k07(std::vector<int> v) -> const int & { for (const int &x : v | std::views::reverse) return x; std::abort(); } // expect: missing-lifetime
auto k08(const std::vector<int> &v) -> std::vector<const int *> { std::vector<int> t = v; std::vector<const int *> o; std::ranges::transform(t, std::back_inserter(o), [](const int &x) { return &x; }); return o; } // expect: unknown-library
auto k10(std::vector<int> &v) -> int { auto it = v.insert(v.begin(), 1); v.clear(); return it != v.end() ? *it : 0; } // expect: invalidated-borrow
auto k11(std::vector<int> &v) -> int { auto it = v.insert(v.end(), 1); return *it; } // expect: maybe-empty
auto k12(std::string &s) -> int { int n = 0; const char *p = std::from_chars(s.data(), s.data() + s.size(), n).ptr; return p == nullptr ? 0 : n; } // expect: unknown-library
auto k13() -> int { std::string s = "1"; std::string t = std::move(s); int n = 0; std::from_chars(s.data(), s.data() + s.size(), n); return n; } // expect: use-after-move
auto k14(const std::deque<std::string> &d) -> const std::string & { std::deque<std::string> e = d; return e.front(); } // expect: dangling-borrow
auto k15() -> int { std::stack<const int *> s; { int a = 1; s.push(&a); } const int *p = s.top(); return p == nullptr ? 1 : 0; } // expect: unknown-library
auto k16() -> int { std::variant<const int *, int> s; { int a = 1; s = &a; } return std::holds_alternative<int>(s) ? 1 : 0; } // expect: unknown-library
auto k17(std::vector<int> &v, std::vector<int> &w) -> void { v.insert(v.begin(), w.begin(), v.end()); } // expect: unknown-library
auto k18(std::vector<int> &v, std::vector<int> &w) -> void { v.insert(v.begin(), w.end(), w.begin()); } // expect: unknown-library
auto k19(std::vector<P> &v) -> void { std::ranges::sort(v, {}, [](const P &p) { return p.id; }); } // expect: unknown-library
auto k20(std::vector<int> &v) -> void { v.insert(v.begin(), 3, 1); } // expect: unknown-library
auto k21(std::vector<int> &v) -> void { v.insert(v.begin(), {1, 2}); } // expect: unknown-library
auto k22(std::size_t i) -> int { static int t[4] = {}; int *p = &t[i]; return p == nullptr ? 1 : 0; } // expect: bounds expect: mutable-global
auto k23(std::size_t i) -> int { int t[4] = {}; t[i] += 1; t[i]++; return t[0]; } // expect: bounds
auto k25(int *t, std::size_t i) -> int { return t[i]; } // expect: raw-pointer
auto k26(int t[4], std::size_t i) -> int { return t[i]; } // expect: raw-pointer
auto k27(std::size_t i) -> int { int t[2][3] = {}; const auto &r = t[i]; return r[0]; } // expect: bounds
struct Odd { int id; Odd(const Odd &) = default; Odd &operator=(const Odd &) { id = 0; return *this; } };
auto k28(std::vector<Odd> &v) -> void { std::ranges::sort(v, {}, &Odd::id); } // expect: unknown-library
auto k30(std::vector<int> &v) -> int { const auto [a, b] = std::ranges::minmax(v); return a + b; } // expect: unknown-library
} // namespace bad
