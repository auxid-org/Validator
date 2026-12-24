#include <auxid/validator.hpp>
#include <memory>
#include <string>
#include <string_view>
#include <vector>
#include <optional>
#include <cstdlib>
#define AU_UNSAFE [[clang::suppress("au::unsafe")]]
AU_PROFILE(strict);
using S = std::string; using V = std::string_view;
struct D { auto operator()(int *p) const -> void {
  // SAFETY: owned
  AU_UNSAFE delete p; } };
struct AU_LIFETIME(a) Log { const S &AU_IN(a) s; explicit Log(const S &AU_IN(a) x) : s(x) {} auto operator()(int *p) const -> void {
  // SAFETY: owned
  AU_UNSAFE { delete p; if (s.empty()) std::abort(); } } };
using B = std::unique_ptr<int, D>; using L = std::unique_ptr<int, Log>;
auto mk() -> B {
  // SAFETY: new
  AU_UNSAFE return B(new int(1)); }
auto mkl(const S &s) -> L {
  // SAFETY: new
  AU_UNSAFE return L(new int(1), Log(s)); }
auto d1() -> int { S s = "x"; L l = mkl(s); s.clear(); return 0; } // expect
auto d2() -> bool { L l = mkl(S("tttttttttttttttttttttttttttttttttttt")); return l != nullptr; } // expect
auto d3() -> int { const int *p = nullptr; { B b = mk(); p = b.get(); } return p != nullptr; } // expect
//auto d4() -> void { std::unique_ptr<int> u = std::make_unique<int>(1); B b(std::move(u)); } 
//auto d5() -> void { B b = mk(); std::unique_ptr<int> u = std::move(b); } 
auto d6() -> void { B b = mk(); int *p = b.release(); static_cast<void>(p); } // expect
auto d7() -> int { B b = mk(); B c = std::move(b); return *b; } // expect
auto d8() -> void { B b = mk(); B c = mk(); b.reset(c.get()); } // expect
auto d9(std::unique_ptr<int[], D> &p) -> int { return p[0]; } // expect
auto d10() -> void { B b = mk(); auto &d = b.get_deleter(); d(b.get()); } // expect
struct DD { D d; S s; auto operator()(int *p) const -> void { d(p); } }; // expect
auto d11(std::unique_ptr<int, DD> p) -> void { static_cast<void>(p); } // expect
auto d13(std::optional<B> b) -> int { return b ? **b : 0; } // expect
struct Base { int x = 0; }; struct Der : Base { S s; };
struct DB { auto operator()(Base *p) const -> void {
  // SAFETY: owned
  AU_UNSAFE delete p; } };
//auto d14(std::unique_ptr<Der> p) -> std::unique_ptr<Base, DB> { return p; } 
// moves
struct A { S a; S b; auto touch() -> void { a = "q"; } auto f1() -> void { const S x = std::move(a); touch(); } // expect
 auto f2() -> S { S x = std::move(a); auto g = [this] { return a.size(); }; g(); a = ""; return x; } // expect
 auto f3(bool q) -> void { S x = std::move(a); if (q) return; a = x; } // expect
 auto f4() -> void { S x = std::move(a); a = std::move(b); b = std::move(x); }
 auto f5(A &o) -> void { a = std::move(o.a); o.a = "x"; }
 auto f6(A &o) -> void { a = std::move(o.a); } // expect
 auto f7() const -> S { return std::move(a); } // expect
 auto f8() -> void { auto g = [this] { return std::move(a); }; const S x = g(); } // expect
 auto f9() && -> A { return std::move(*this); }
 auto f10() -> S { S x = std::move(*this).a; return x; } // expect
 auto f11() -> const S & { S x = std::move(a); a = "n"; return a; }
 auto f12() -> std::size_t { const S &r = a; S x = std::move(a); a = "n"; return r.size(); } // expect
};
struct P { std::unique_ptr<int> p = std::make_unique<int>(1); auto f() -> int { if (!p) return 0; auto q = std::move(p); p = std::move(q); return *p; } // expect
 auto g() -> int { if (!p) return 0; auto q = std::move(p); const int r = *p; p = std::move(q); return r; } }; // expect
auto m1(A &x) -> void { while (true) { const S y = std::move(x.a); if (y.empty()) break; x.a = "k"; } } // expect
auto m2(std::vector<S> &v) -> void { for (auto &s : v) { const S t = std::move(s); } } // expect
auto m3(std::vector<S> &v) -> void { for (auto &s : v) { const S t = std::move(s); s = "e"; } }
auto m4(A &x) -> A { A y = std::move(x); x.a = "1"; x.b = "2"; return y; }
auto m5(A &x) -> A { A y = std::move(x); x.a = "1"; return y; } // expect
auto m6(A &x, A &z) -> void { A y = std::move(x); x = std::move(z); z = std::move(y); }
auto m7() -> std::size_t { A x; A &r = x; const S t = std::move(r.a); r.a = ""; return x.a.size() + t.size(); }
auto m8() -> std::size_t { A x; A &r = x; const S t = std::move(r.a); const auto n = x.a.size(); return n + t.size(); } // expect
auto m9(std::optional<S> &o) -> S { return std::move(*o); } // expect
struct C { A a; int n = 0; auto t() -> A { A x = std::move(a); a.a = "1"; a.b = "2"; n = 1; return x; } auto u() -> A { A x = std::move(a); a.a = "1"; n = 1; return x; } }; // expect
auto m10(A &&x) -> S { return std::move(x.a); }
auto m11(A &x) -> void { A &y = x; const A z = std::move(y); x.a = "1"; x.b = "2"; } // expect
auto m12(const A &x) -> S { S s = std::move(x.a); return s; } // expect
auto m13(A &x) -> std::size_t { V v = x.a; S s = std::move(x.a); x.a = "k"; return v.size(); } // expect
struct Sw { S s; Sw() { const S t = std::move(s); } // expect
 ~Sw() { const S t = std::move(s); } };
// mentions
struct U { S a; S b; auto f() -> std::size_t { const char &c = a[0];
  // SAFETY: x
  AU_UNSAFE b.clear();
  return static_cast<std::size_t>(c); }
 auto g() -> std::size_t { const char &c = a[0];
  // SAFETY: x
  AU_UNSAFE a.clear();
  return static_cast<std::size_t>(c); } // expect
 auto h() -> std::size_t { const char &c = a[0];
  // SAFETY: x
  AU_UNSAFE f();
  return static_cast<std::size_t>(c); } // expect
 auto i() -> std::size_t { const char &c = a[0];
  // SAFETY: x
  AU_UNSAFE { auto &me = *this; me.a.clear(); }
  return static_cast<std::size_t>(c); } // expect
};
auto n1(int n) -> const int & {
  // SAFETY: x
  AU_UNSAFE const int &r = n;
  return r; } // expect
auto n2() -> const int * {
  int a[3] = {1, 2, 3};
  // SAFETY: x
  AU_UNSAFE const int *p = a + 1;
  return p; } // expect
auto n3(V v) -> V { S s(v);
  // SAFETY: x
  AU_UNSAFE V w = v.empty() ? V(s) : v;
  return w; } // expect
template<class... T> struct Pk { int n = 0; };
auto k1(Pk<V, S> p) -> void { static_cast<void>(p); }
auto k2() -> Pk<V> { return Pk<V>{}; }
template<class... T> struct Fn : T... { using T::operator()...; };
auto k3() -> int { S s = "a"; auto l = [&s] { s.clear(); return 1; }; Fn<decltype(l)> f{l}; return f(); } // expect
auto z1(int n) -> int { auto g = [n] { struct Lc { const int &r() const { const int q = 1; return q; } }; return Lc{}.r() + n; }; return g(); } // expect
auto z2() -> char * { return nullptr; }
auto z3() -> const char * { return z2(); } // expect
