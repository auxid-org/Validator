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

namespace staticm_view
{
struct S { static auto id(const std::string &x) -> std::string_view { return x; } };
auto attack() -> int { std::string_view v = S::id(lng()); return v[1]; }
} // namespace staticm_view
