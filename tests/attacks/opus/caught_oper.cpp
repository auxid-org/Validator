// Attacks that the checker refuses. Each namespace is one attack and must keep at least one error.
#include <auxid/validator.hpp>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>
AU_PROFILE(strict);
auto lng() -> std::string { return "tttttttttttttttttttttttttttttttttttttttttttttttt"; }

namespace oper_plus_grow
{
struct S { std::vector<int> v; S() : v(1) {} auto operator+(int n) -> int & { v.push_back(n); return v[0]; } };
auto attack() -> int { S s; int &a = s + 1; int &b = s + 2; s + 3; return a; }
} // namespace oper_plus_grow

namespace oper_comma
{
struct S { std::vector<int> v; S() : v(1) {} auto operator,(int n) -> int { v.push_back(n); v.push_back(n); return n; } };
auto attack() -> int { S s; const int &r = s.v[0]; int k = (s, 1); return r + k; }
} // namespace oper_comma

namespace oper_andand
{
struct S { std::vector<int> v; S() : v(1) {} auto operator&&(int n) -> bool { v.push_back(n); v.push_back(n); return true; } };
auto attack() -> int { S s; const int &r = s.v[0]; bool k = s && 1; return r + k; }
} // namespace oper_andand

namespace oper_addressof
{
struct S { std::vector<int> v; S() : v(1) {} auto operator&() -> int { v.push_back(1); v.push_back(1); return 1; } };
auto attack() -> int { S s; const int &r = s.v[0]; int k = &s; return r + k; }
} // namespace oper_addressof

namespace oper_index
{
struct S { std::vector<int> v; S() : v(1) {} auto operator[](int n) -> int & { v.push_back(n); return v[0]; } };
auto attack() -> int { S s; int &r = s[1]; s[2]; s[3]; return r; }
} // namespace oper_index

namespace oper_cmp_mutates
{
struct S { std::vector<int> v; S() : v(1) {} auto operator==(int n) -> bool { v.push_back(n); v.push_back(n); return true; } };
auto attack() -> int { S s; const int &r = s.v[0]; bool k = s != 1; return r + k; }
} // namespace oper_cmp_mutates

namespace oper_cmp_reversed
{
struct S { std::vector<int> v; S() : v(1) {} auto operator==(int n) -> bool { v.push_back(n); v.push_back(n); return true; } };
auto attack() -> int { S s; const int &r = s.v[0]; bool k = 1 == s; return r + k; }
} // namespace oper_cmp_reversed

namespace oper_user_assign_escape
{
struct S { std::vector<int> v; S() : v(1) {} S(const S &) = default; auto operator=(const S &o) -> S & { v = o.v; return *this; } };
auto attack() -> int { S s; S t; const int &r = s.v[0]; s = t; t.v.resize(1000); s = t; return r; }
} // namespace oper_user_assign_escape
