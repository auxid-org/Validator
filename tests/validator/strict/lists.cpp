#include <auxid/validator.hpp>
#include <cstdlib>
#include <initializer_list>
#include <string>
#include <string_view>
#include <vector>

// Loops over a list, written in the loop or a parameter, and declarations inside functions.
AU_PROFILE(strict);

enum class Color { Red, Green };
auto m01() -> int { int n = 0; for (const int x : {1, 2, 3}) n += x; return n; }
auto m02() -> std::size_t { std::size_t n = 0; for (const std::string_view s : {std::string_view("a"), std::string_view("b")}) n += s.size(); return n; }
auto m03(std::initializer_list<int> l) -> int { int n = 0; for (const int &x : l) n += x; return n; }
auto m04(Color c) -> int { using enum Color; switch (c) { case Red: return 1; case Green: return 2; } return 0; }
auto m05() -> int { struct Point { int x; int y; }; const Point p{1, 2}; return p.x + p.y; }
auto m06() -> int { struct Counter { int n = 0; auto next() -> int { return ++n; } }; Counter c; c.next(); return c.n; }
struct Store { std::vector<int> items; int count = 0;
  auto bump() -> void { ++count; }
  auto size() const -> std::size_t { return items.size(); }
  auto run() -> void { auto &v = items; v.push_back(1); bump(); v.push_back(2); } // expect: invalidated-borrow
  auto run2() -> std::size_t { auto &v = items; v.push_back(1); const std::size_t n = size(); v.push_back(2); return n; } // expect: invalidated-borrow
  auto run3() const -> std::size_t { const auto &v = items; const std::size_t n = size(); return n + v.size(); }
  auto run4() -> int { auto &v = items; count = 3; v.push_back(count); return v[0]; } };
auto n01() -> int { const int *p = nullptr; for (const int &x : {1, 2, 3}) p = &x; return p == nullptr ? 0 : 1; } // expect: dangling-borrow
auto n02() -> std::size_t { std::string_view s; for (const std::string &x : {std::string("a"), std::string("b")}) s = x; return s.size(); } // expect: dangling-borrow
auto n03(std::initializer_list<int> l) -> const int * { const int *p = nullptr; for (const int &x : l) p = &x; return p; } // expect: missing-lifetime
auto n04(std::initializer_list<int> l) -> const int & { for (const int &x : l) return x; std::abort(); } // expect: missing-lifetime
auto n05() -> std::string_view { for (const std::string_view s : {std::string_view("a")}) return s; return ""; } // expect: missing-lifetime
auto n06() -> std::size_t { std::string a = "x"; std::size_t n = 0; for (const std::string_view s : {std::string_view(a)}) { a += "y"; n += s.size(); } return n; } // expect: invalidated-borrow
auto n07() -> std::size_t { std::size_t n = 0; std::string_view k; for (const std::string_view s : {std::string_view("a")}) k = s; { std::string t = "a"; for (const std::string_view s : {std::string_view(t)}) k = s; } n += k.size(); return n; } // expect: dangling-borrow
auto n08(const std::string &q) -> std::size_t { std::size_t n = 0; for (const std::string_view s : {std::string_view(q + "a"), std::string_view(q)}) n += s.size(); return n; } // expect: dangling-borrow
auto n09(std::initializer_list<std::string_view> l) -> std::string_view { std::string_view k; for (const std::string_view s : l) k = s; return k; }
auto n10() -> int { int a = 1; int n = 0; for (int *p : {&a}) { *p = 2; n += a; } return n; } // expect: invalidated-borrow expect: raw-pointer
auto make() -> std::initializer_list<int>;
auto n11() -> int { int n = 0; for (const int x : make()) n += x; return n; } // expect: unsupported
auto n12() -> int { const auto l = {1, 2}; int n = 0; for (const int x : l) n += x; return n; } // expect: unsupported
auto n13() -> std::size_t { std::vector<std::string_view> v; for (const std::string &x : {std::string("a")}) v.push_back(x); return v.size(); } // expect: dangling-borrow
auto last(std::initializer_list<std::string_view> l) -> std::string_view { std::string_view k; for (const std::string_view s : l) k = s; return k; }
auto o01() -> std::size_t { std::string_view k; { const std::string t = "a"; k = last({std::string_view(t)}); } return k.size(); } // expect: dangling-borrow
auto o02() -> std::size_t { const std::string_view k = last({std::string_view(std::string("a"))}); return k.size(); } // expect: dangling-borrow
auto ref(std::initializer_list<std::string_view> l) -> const std::string_view & { for (const std::string_view &s : l) return s; std::abort(); } // expect: dangling-borrow
auto o03() -> std::size_t { const std::string t = "a"; const std::string_view &k = ref({std::string_view(t)}); return k.size(); }
auto o04(std::string &t) -> std::size_t { const std::string_view k = last({std::string_view(t)}); t += "a"; return k.size(); } // expect: invalidated-borrow
auto ptr(std::initializer_list<int> AU_IN(a) l) -> const int *AU_IN(a) { const int *p = nullptr; for (const int &x : l) p = &x; return p; } // expect: missing-lifetime
auto o05() -> int { const int *p = ptr({1, 2}); return p == nullptr ? 0 : 1; } // expect: missing-lifetime
auto o06(std::initializer_list<int> l) -> int { const auto f = [l]() -> int { int n = 0; for (const int x : l) n += x; return n; }; return f(); } // expect: unsupported
auto o07(std::initializer_list<int> l) -> int { const auto f = [&l]() -> int { int n = 0; for (const int x : l) n += x; return n; }; return f(); } // expect: unsupported
struct Keep { std::vector<const std::string_view *> v; auto add(std::initializer_list<std::string_view> l) -> void { for (const std::string_view &s : l) v.push_back(&s); } }; // expect: missing-lifetime
auto o08(std::initializer_list<std::string_view> l) -> const std::string_view * { const std::string_view *p = nullptr; for (const std::string_view &s : l) p = &s; return p; } // expect: dangling-borrow
auto o09(std::initializer_list<std::string_view> l) -> std::initializer_list<std::string_view> { return l; } // expect: unsupported
auto o10(std::initializer_list<std::string_view> l, std::string_view &AU_IN(b) out) -> void { for (const std::string_view s : l) out = s; } // expect: lifetime-mismatch
auto fine(std::initializer_list<std::string_view> l) -> std::size_t { std::size_t n = 0; for (const auto &s : l) for (const char c : s) n += c == 'a' ? 1U : 0U; return n; }
auto fine2() -> std::size_t { const std::string t = "aa"; const std::string_view k = last({std::string_view(t), std::string_view("b")}); return k.size() + fine({std::string_view(t)}); }
