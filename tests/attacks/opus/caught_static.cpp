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

namespace static_param_local
{
auto keep(const std::string &AU_IN(static) s) -> std::string_view AU_IN(static) { return s; }
auto attack() -> int { std::string_view v = "a"; { std::string t = lng(); v = keep(t); } return v[1]; }
} // namespace static_param_local

namespace static_field_ctor_param
{
struct H { std::string_view AU_IN(static) v; explicit H(std::string_view x) : v(x) {} };
auto attack() -> int { H h(lng()); return h.v[1]; }
} // namespace static_field_ctor_param

namespace static_out_ref
{
void set(std::string_view AU_IN(static) &o, std::string_view AU_IN(static) x) { o = x; }
auto attack() -> int { std::string_view v = "a"; { std::string t = lng(); set(v, t); } return v[1]; }
} // namespace static_out_ref

namespace static_lifetime_named_static
{
struct AU_LIFETIME(static) H { std::string_view AU_IN(static) v; };
auto attack() -> int { H h{lng()}; return h.v[1]; }
} // namespace static_lifetime_named_static
