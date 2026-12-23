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

namespace conv_op_view
{
struct S { std::string s; S() : s(lng()) {} operator std::string_view() const { return s; } };
auto attack() -> int { std::string_view v = S(); return v[1]; }
} // namespace conv_op_view

namespace conv_op_view_arg
{
struct S { std::string s; S() : s(lng()) {} operator std::string_view() const { return s; } };
auto attack() -> int { std::optional<std::string_view> v; { S s; v = s; } return (*v)[1]; }
} // namespace conv_op_view_arg

namespace conv_op_ref
{
struct S { std::vector<int> s; S() : s(1) {} operator int &() { return s[0]; } };
auto attack() -> int { S s; int &r = s; s.s.push_back(1); s.s.push_back(1); return r; }
} // namespace conv_op_ref

namespace conv_converting_ctor
{
struct AU_LIFETIME(a) R { const std::string &AU_IN(a) r; R(const std::string &AU_IN(a) x) : r(x) {} };
auto f(R r) -> const std::string & { return r.r; }
auto attack() -> int { const std::string &s = f(lng()); return s[1]; }
} // namespace conv_converting_ctor

namespace conv_explicit_bool_state
{
struct S { std::vector<int> v; S() : v(1) {} explicit operator bool() { v.push_back(1); v.push_back(2); return true; } };
auto attack() -> int { S s; const int &r = s.v[0]; if (s) return r; return 0; }
} // namespace conv_explicit_bool_state
