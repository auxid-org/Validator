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

namespace builtin_unreachable
{
auto attack() -> int { __builtin_unreachable(); }
} // namespace builtin_unreachable

namespace builtin_bitcast
{
auto attack() -> int { long long x = 1234567; const int *p = __builtin_bit_cast(const int *, x); return p == nullptr; }
} // namespace builtin_bitcast

namespace builtin_alloca
{
auto attack() -> int { return __builtin_alloca(10) == nullptr; }
} // namespace builtin_alloca

namespace builtin_compound_literal
{
auto attack() -> int { return ((int[]){1, 2})[1]; }
} // namespace builtin_compound_literal

namespace builtin_memcpy2
{
auto attack() -> int { int x = 0; int y = 1; __builtin_memcpy(&x, &y, 400); return x; }
} // namespace builtin_memcpy2

namespace builtin_strlen
{
auto attack() -> int { return __builtin_strlen(nullptr); }
} // namespace builtin_strlen
