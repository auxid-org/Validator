#include <auxid/validator.hpp>
#include <optional>
#include <vector>
#include <string>
AU_PROFILE(strict);
auto ok1() -> int {
  std::vector<int> v = {1};
  std::optional o{[&v] { v.push_back(2); }};
  (*o)();
  return v[0];
}
auto bad1() -> int {
  std::vector<int> v = {1};
  const int &r = v[0];
  std::optional o{[&v] { v.push_back(2); }};
  (*o)();
  return r;
}
auto bad2() -> int {
  std::vector<int> v = {1};
  auto f = [&v] { v.push_back(2); };
  std::optional o{f}; // copies a changing lambda
  const int &r = v[0];
  f();
  (*o)();
  return r;
}
struct M { std::string s = "a string that is long enough for the heap"; std::vector<int> v = {1, 2}; int n = 3; };
auto ok2() -> int { M m; return m.n + m.v[0]; }
struct B1 { std::string_view AU_IN(static) v = std::string("temp"); };
struct B2 { int b = a; int a = 1; };
struct T { static auto f() -> int { return 1; } };
auto grow(std::vector<int> &v) -> int { v.push_back(1); return 1; }
auto bad3() -> int { std::vector<int> v = {1}; int &r = v[0]; T t; return (grow(v), t).f() + r; }
auto mk(std::vector<int> &v) { return [&v] { v.push_back(1); }; }
struct AU_LIFETIME(a) Hid { decltype(mk(std::declval<std::vector<int> &>())) AU_IN(a) f; };
