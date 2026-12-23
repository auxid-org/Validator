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

namespace derived_slice_assign
{
struct AU_LIFETIME(a) D { std::string_view AU_IN(a) v; }; struct B { int n; B() : n(0) {} };
auto attack() -> int { D d{"a"}; { std::string s = lng(); D e{s}; auto &r = d; r = e; } return d.v[1]; }
} // namespace derived_slice_assign

namespace derived_unrelated_assign_path
{
auto attack() -> int { std::pair<std::string_view, std::string_view> p{"a", "b"}; { std::string s = lng(); std::pair<std::string_view, std::string_view> q{s, "c"}; p = q; p.second = "d"; } return p.first[1]; }
} // namespace derived_unrelated_assign_path
