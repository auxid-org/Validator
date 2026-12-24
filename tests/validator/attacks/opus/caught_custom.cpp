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

namespace custom_nested_copy_borrows_source
{
struct AU_LIFETIME(a) M { std::string own; std::string_view AU_IN(a) v; explicit M(std::string_view AU_IN(a) x) : own(lng()), v(x) {} M(const M &AU_IN(a) o) : own(lng()), v(o.own) {} };
struct AU_LIFETIME(a) W { M AU_IN(a) m; };
auto attack() -> int { std::optional<W> r; { W w{M("abc")}; W z = w; r = z; } W q = *r; r = std::nullopt; return q.m.v[1]; }
} // namespace custom_nested_copy_borrows_source

namespace custom_pair_noop_assign
{
struct AU_LIFETIME(a) M { std::string_view AU_IN(a) v; explicit M(std::string_view AU_IN(a) x) : v(x) {} M(const M &) = default; auto operator=(const M &AU_IN(b) o) -> M AU_IN(a) & { return *this; } };
auto attack() -> int { std::string t = lng(); std::pair<M, int> b{M(t), 1}; std::pair<M, int> c{M("x"), 1}; b = c; t = "a"; t.reserve(1000); return b.first.v[1]; }
} // namespace custom_pair_noop_assign
