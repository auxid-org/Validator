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

namespace macro_hidden
{
#define KEEP(x, y) do { std::string t = y; x = t; } while (false)
auto attack() -> int { std::string_view v = "a"; KEEP(v, lng()); return v[1]; }
} // namespace macro_hidden
