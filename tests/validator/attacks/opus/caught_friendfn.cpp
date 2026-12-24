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

namespace friendfn_view
{
struct S { std::string s; S() : s(lng()) {} friend auto peek(const S &x) -> std::string_view { return x.s; } };
auto attack() -> int { std::string_view v = peek(S()); return v[1]; }
} // namespace friendfn_view
