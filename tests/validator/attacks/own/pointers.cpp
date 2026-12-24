#include <auxid/validator.hpp>
#include <memory>
#include <string>
#include <string_view>
#include <functional>
#include <vector>
#include <optional>
#include <array>
#include <cstdlib>
#define AU_UNSAFE [[clang::suppress("au::unsafe")]]
AU_PROFILE(strict);
using S = std::string; using V = std::string_view;
using Run = int (*)(int);
auto id(int x) -> int { return x; }
struct A { S a; S b; auto touch() -> void { a = "q"; } };
// function pointers
auto p1(Run f) -> int { auto g = [&f] { f = nullptr; }; if (f) { g(); return f(1); } return 0; } // expect
auto p2(Run &f, Run &g) -> int { if (f) { g = nullptr; return f(1); } return 0; }
struct H { Run r = nullptr; auto clear() -> void { r = nullptr; } auto go() -> int { if (r) { clear(); return r(1); } return 0; } }; // expect
auto p3(H h) -> int { if (h.r) { h = H{}; return h.r(1); } return 0; } // expect
auto p4(bool b) -> int { Run f = b ? &id : nullptr; return f(1); } // expect
auto p5() -> int { Run f{}; return f(1); } // expect
auto p6() -> int { H h; return h.r(1); } // expect
auto p7(Run f, int n) -> int { int t = 0; if (f) for (int i = 0; i < n; ++i) { t += f(i); f = nullptr; } return t; } // expect
auto p8(Run f) -> int { while (f) { return f(1); } return f(1); } // expect
auto p9(std::optional<Run> f) -> int { return f ? (*f)(1) : 0; } // expect
auto p10(const std::array<Run, 2> &f) -> int { return f[0](1); } // expect
auto id2(V v) -> V { return v; }
auto p11() -> std::size_t { V (*const f)(V) = &id2; V v = f(S("tttttttttttttttttttttttttttttttt")); return v.size(); } // expect
auto app(std::vector<V> &v, V x) -> void { static_cast<void>(v); static_cast<void>(x); }
auto p12() -> std::size_t { void (*const f)(std::vector<V> &, V) = &app; std::vector<V> v; { S s("x"); f(v, s); } return v.size(); }
template<class T> auto tkeep(std::vector<T> &v, T x) -> void { v.push_back(x); }
auto p13() -> void { void (*const f)(std::vector<V> &, V) = &tkeep<V>; static_cast<void>(f); } // expect
auto change(S &s) -> int { s = "l"; return 1; }
auto p14() -> std::size_t { int (*const f)(S &) = &change; S s = "abc"; const char &c = s[0]; f(s); return static_cast<std::size_t>(c); } // expect
auto p15() -> int { int (*const f)(S &) = &change; S s = "abc"; return f(s) + static_cast<int>(s.size()); } // expect
auto two(S &a, S &b) -> int { a = b; return 0; }
auto p16() -> int { int (*const f)(S &, S &) = &two; S s; return f(s, s); } // expect
struct M { auto m(int) -> int { return 0; } static auto s(int x) -> int { return x; } };
auto p17() -> void { auto f = &M::m; static_cast<void>(f); } // expect
auto p18() -> int { const Run f = &M::s; return f(1); }
auto p19() -> void { std::function<int(int)> f = &id; } // expect
auto p20(void *v) -> int { auto f = reinterpret_cast<Run>(v); return f ? f(1) : 0; } // expect
auto ref() -> const S & { static const S *p = nullptr; return *p; } // expect
auto p21(Run f) -> int { Run &g = f; if (f) { g = nullptr; return f(1); } return 0; } // expect
auto p22(Run f) -> int { if (f) { Run &g = f; g = nullptr; return f(1); } return 0; } // expect
auto p23(Run f, Run g) -> int { if (f || g) return f(1); return 0; } // expect
auto p24(Run f) -> int { if (!f) { } return f(1); } // expect
auto p25(Run f) -> int { if (!f) return 0; return f(1); }
auto p26(Run f) -> int { if (!f) std::abort(); return f(1); }
template<class F> auto callit(F f) -> int { return f(1); } // expect
auto p27() -> int { return callit(&id); }
auto p28(std::vector<Run> &v) -> int { const Run f = v[0]; if (f) { v.clear(); return f(1); } return 0; }
auto p29(std::vector<Run> &v) -> int { const Run &f = v[0]; if (f) { v.clear(); return f(1); } return 0; } // expect
int g_n = 0;
auto thr(int x) noexcept -> int { return x; }
auto p30() -> int { const Run f = thr; int (*const h)(int) noexcept = thr; return f(1) + h(1); }
struct Q { S s = "tttttttttttttttttttttttttttttttttttttt"; const S &(*f)(const Q &) = nullptr; auto get() const -> const S & { if (f) return f(*this); return s; } };
auto p31() -> std::size_t { const Q q; const S &r = Q{}.get(); return r.size(); } // expect
auto raw(int *p) -> int * { return p; }
auto p32() -> bool { int *(*const f)(int *) = &raw; int *p = nullptr; { int x = 1; p = f(&x); } return p != nullptr; } // expect
