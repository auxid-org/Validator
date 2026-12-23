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

namespace sbind_pair
{
auto attack() -> int { std::pair<std::string, int> p{lng(), 1}; auto &[a, b] = p; const char &c = a[1]; p.first = "x"; return c; }
} // namespace sbind_pair
