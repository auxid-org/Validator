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

namespace annot_via_typedef
{
using V AU_LIFETIME(zz) = std::string_view;
auto f(V x) -> V { return x; }
auto attack() -> int { V v = f(lng()); return v[1]; }
} // namespace annot_via_typedef

namespace annot_typo_region
{
auto f(const std::string &AU_IN(a) x) -> const std::string &AU_IN(b) { return x; }
auto attack() -> int { return f(lng())[1]; }
} // namespace annot_typo_region
