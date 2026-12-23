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

namespace swit_reachable_nested
{
auto attack() -> int { int k = 2; std::vector<int> v(1); const int &r = v[0]; switch (k) { case 1: { case 2: v.clear(); v.reserve(100); } } return r; }
} // namespace swit_reachable_nested
