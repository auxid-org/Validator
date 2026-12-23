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

namespace ptriter_optional_in_place
{
auto attack() -> int { std::optional<std::string> o(std::in_place, "abc", 100); return (*o)[50]; }
} // namespace ptriter_optional_in_place
