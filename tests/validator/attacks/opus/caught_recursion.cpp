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

namespace recursion_pick
{
auto f(const std::string &AU_IN(a) x, const std::string &AU_IN(b) y, int n) -> const std::string &AU_IN(a) { if (n == 0) return x; return f(y, x, n - 1); }
auto attack() -> int { std::string a = "a"; const std::string &r = f(a, lng(), 1); return r[1]; }
} // namespace recursion_pick
