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

namespace this_elided_two
{
struct S { std::string a; S() : a(lng()) {} auto get(const std::string &o) const -> const std::string & { return a; } };
auto attack() -> int { std::string o; const std::string &v = S().get(o); return v[2]; }
} // namespace this_elided_two

namespace this_lambda_this
{
struct S { std::string s; S() : s(lng()) {} auto l() const { return [this] { return s[1]; }; } };
auto attack() -> int { auto l = S().l(); return l(); }
} // namespace this_lambda_this

namespace this_base_ref
{
struct B { std::string s; B() : s(lng()) {} }; struct D : B { auto me() const -> const B & { return *this; } };
auto attack() -> int { const B &b = D().me(); return b.s[1]; }
} // namespace this_base_ref

namespace this_rvalue_chain
{
struct S { std::string s; S() : s(lng()) {} auto self() -> S & { return *this; } };
auto attack() -> int { S &x = S().self(); return x.s[1]; }
} // namespace this_rvalue_chain
