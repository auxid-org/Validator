#include <auxid/validator.hpp>
#include <array>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>
#define AU_UNSAFE [[clang::suppress("au::unsafe")]]
AU_PROFILE(strict);
using S = std::string; using Vec = std::vector<int>; using Sp = std::span<int>; using CS = std::span<const int>;
// good
auto g1(Sp s) -> void { for (std::size_t i = 0; i < s.size(); ++i) s[i] = static_cast<int>(i); }
auto g2(Vec &v) -> void { g1(v); Sp s(v); s[0] = 1; s[0] = s[1] + s[2]; g1(s); g1(s.subspan(1)); s[1] += 2; v.clear(); }
auto g3() -> int { int a[4] = {}; Sp s(a); for (int &x : s) x = 2; for (const int x : s) { if (x > 9) break; } return a[0]; }
auto g4(Sp s) -> int { const CS c = s; int t = 0; for (const int x : c) t += x; s[0] = t; return t; }
auto g5(std::span<int, 2> s) -> void { s[0] = 1; s[1] = 2; }
auto g6() -> int { std::array<int, 2> a{}; g5(a); return a[0]; }
auto g7(Vec &v) -> Sp { return v; }
auto g8(Sp s) -> Sp { return s; }
auto g9(Vec &v) -> void { Sp s = g7(v); Sp t = s; t[0] = 1; s[0] = 2; g8(s)[0] = 3; }
auto g10(std::span<S> s) -> void { s[0] = "x"; s[0].push_back('c'); if (!s.empty()) s.front() = s.back(); }
// bad
auto b1(Vec &v) -> int { Sp s(v); v.push_back(1); return s[0]; } // expect
auto b2(Vec &v) -> void { Sp s(v); v.clear(); s[0] = 1; } // expect
auto b3(const Vec &v) -> void { Sp s(const_cast<Vec &>(v)); s[0] = 1; } // expect
auto b4() -> Sp { Vec v(3); return v; } // expect
auto b5() -> Sp { int a[3] = {}; return a; } // expect
auto b6(std::span<S> s) -> std::size_t { const S &r = s[0]; s[0] = "long long long long long"; return r.size(); }
auto b7(std::span<S> s) -> std::size_t { std::string_view r = s[0]; s[0] = "long long long long long"; return r.size(); } // expect
auto b8(std::span<S> s) -> std::size_t { std::span<S> t = s; std::string_view r = t[0]; s[0] = "l"; return r.size(); } // expect
auto b9(std::span<S> s) -> std::size_t { std::string_view r = s[0]; std::span<S> t = s; t[0] = "l"; return r.size(); } // expect
auto two(std::span<S> a, std::span<S> b) -> std::size_t { std::string_view r = a[0]; b[0] = "l"; return r.size(); }
auto b10(std::span<S> s) -> std::size_t { return two(s, s); } // expect
auto b11(std::vector<S> &v) -> std::size_t { return two(v, v); } // expect
auto b12(std::vector<S> &v) -> std::size_t { return two(std::span<S>(v), std::span<S>(v)); } // expect
auto mix(std::span<S> a, const S &b) -> std::size_t { std::string_view r = b; a[0] = "l"; return r.size(); }
auto b13(std::span<S> s) -> std::size_t { return mix(s, s[0]); } // expect
auto b14(std::span<S> s) -> std::size_t { return mix(s.subspan(0), s[0]); } // expect
auto b15(std::span<S> s) -> void { for (S &x : s) { s[0] = "a"; x = "b"; } } // expect
auto b16(Vec &v) -> void { Sp s(v); for (int &x : s) { v.clear(); x = 1; } } // expect
auto b17(Vec &v) -> void { for (int &x : Sp(v)) { v.clear(); x = 1; } } // expect
auto b18(Vec &v) -> void { Sp s(v); auto f = [s] { s[0] = 1; }; v.clear(); f(); } // expect
auto b19(Vec &v) -> void { Sp s(v); auto f = [&s] { s[0] = 1; }; v.clear(); f(); } // expect
struct F1 { Sp s; }; // expect
struct AU_LIFETIME(a) F2 { Sp AU_IN(a) s; }; // expect
auto b20(std::optional<Sp> o) -> void { static_cast<void>(o); } // expect
auto b21(const Sp &o) -> void { o[0] = 1; } // expect
auto b22(const Vec &v) -> Sp { const auto *p = &v; static_cast<void>(p); return const_cast<Vec &>(v); } // expect
struct O { Vec v; auto all() -> Sp { return v; } auto some() const -> CS { return v; } auto wrong() const -> Sp { return Sp(const_cast<Vec &>(v)); } }; // expect
auto b23(O &o) -> int { Sp s = o.all(); o.v.clear(); return s[0]; } // expect
auto b24(O &o) -> int { Sp s = o.all(); Sp t = o.all(); return s[0] + t[0]; } // expect
auto b25() -> int { Sp s = O{Vec(1)}.all(); return s[0]; } // expect
auto b26(int *p) -> Sp { return Sp(p, 4); } // expect
auto b27(Sp s) -> int { const CS c = s; s[0] = 1; return c[0]; } // expect
auto b28(std::span<std::string_view> s) -> void { s[0] = S("x"); } // expect
auto b29(Vec &v) -> void { Sp s; { Vec w(1); s = w; } s[0] = 1; } // expect
auto b30(Vec &v) -> void { Sp s; s = v; v.clear(); s[0] = 1; } // expect
auto b31(Vec &v) -> int { int &r = Sp(v)[0]; v.clear(); return r; } // expect
auto b32(Vec &v) -> int { int &r = Sp(v).subspan(1).front(); v.clear(); return r; } // expect
auto b33(Vec &v, bool q) -> int { Sp s(v); Sp t(v); Sp u = q ? s : t; return u[0]; } // expect
auto b34(Vec &v) -> int * { Sp s(v); return s.data(); } // expect
auto b35(std::vector<std::unique_ptr<int>> &v) -> int { std::span<std::unique_ptr<int>> s(v); if (!s[0]) return 0; const auto &p = s[0]; if (!p) return 0; const int &r = *p; s[0].reset(); return r; } // expect
auto b36(Vec &v) -> void { Sp s(v); const auto f = [](Sp x) { x[0] = 1; }; f(s); } // expect
template<class T> auto dup(T x) -> int { T y = x; return y[0] + x[0]; }
auto b37(Vec &v) -> int { return dup(Sp(v)); }
template<class T> auto dup2(T x) -> int { T y = x; const int &r = y[0]; x[0] = 2; return r; } // expect
auto b38(Vec &v) -> int { return dup2(Sp(v)); }
auto b39(Vec &v) -> int { Sp s(v);
  // SAFETY: x
  AU_UNSAFE Sp t = s;
  s[0] = 1; return t[0]; } // expect
auto b40(Vec &v) -> int { const CS c = Sp(v); v.clear(); return c[0]; } // expect
auto b41(Vec &v) -> int { const CS c = Sp(v); const CS d = c; v.clear(); return d[0]; } // expect
struct AU_LIFETIME(a) K { CS AU_IN(a) c; explicit K(CS AU_IN(a) x) : c(x) {} };
auto b42(Vec &v) -> int { const K k{CS(Sp(v))}; v.clear(); return k.c[0]; } // expect
auto b43(std::span<S> s) -> std::size_t { std::span<S> t = std::move(s); return s.size() + t.size(); } // expect
auto b44(Sp s) -> Sp { int a[2] = {}; s = a; return s; } // expect
auto b45(Sp a, Sp b) -> Sp { return a.empty() ? a : b; } // expect
using Fn = Sp (*)(Sp);
auto b46(Vec &v) -> int { const Fn f = &g8; Sp s = f(v); v.clear(); return s[0]; } // expect
auto b47(std::span<S> s) -> void { std::swap(s[0], s[1]); } // expect
auto b48(Vec &v) -> void { auto by = std::as_writable_bytes(Sp(v)); static_cast<void>(by); } // expect
