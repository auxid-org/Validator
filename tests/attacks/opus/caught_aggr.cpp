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

namespace aggr_designated
{
struct AU_LIFETIME(a) H { int n; std::string_view AU_IN(a) v; };
auto attack() -> int { H h{.n = 1, .v = lng()}; return h.v[1]; }
} // namespace aggr_designated

namespace aggr_nested_brace
{
struct AU_LIFETIME(a) I { std::string_view AU_IN(a) v; int n; }; struct AU_LIFETIME(a) H { int k; I AU_IN(a) i; };
auto attack() -> int { H h{1, {lng(), 2}}; return h.i.v[1]; }
} // namespace aggr_nested_brace

namespace aggr_brace_elision
{
struct AU_LIFETIME(a) I { std::string_view AU_IN(a) v; int n; }; struct AU_LIFETIME(a) H { int k; I AU_IN(a) i; };
auto attack() -> int { H h{1, lng(), 2}; return h.i.v[1]; }
} // namespace aggr_brace_elision

namespace aggr_array_of
{
struct AU_LIFETIME(a) I { std::string_view AU_IN(a) v; int n; };
auto attack() -> int { I h[2] = {{"a", 1}, {lng(), 2}}; return h[1].v[1]; }
} // namespace aggr_array_of
