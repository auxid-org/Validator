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

namespace dropck_moved_then_assign
{
struct AU_LIFETIME(a) G { std::string_view AU_IN(a) r; explicit G(std::string_view AU_IN(a) x) : r(x) {} G(const G &) = default; auto operator=(const G &) -> G & = default; ~G() { char c = r[0]; } };
auto attack() -> int { std::optional<G> g; { std::string s = lng(); g = G(s); auto h = std::move(g); } g = std::nullopt; return 0; }
} // namespace dropck_moved_then_assign

namespace dropck_comma_temp
{
struct AU_LIFETIME(a) G { std::string_view AU_IN(a) r; explicit G(std::string_view AU_IN(a) x) : r(x) {} ~G() { char c = r[0]; } auto n() const -> int { return 1; } };
auto attack() -> int { std::string s = lng(); int k = (G(s).n(), s.clear(), s.reserve(1000), 1); return k; }
} // namespace dropck_comma_temp

namespace dropck_temp_lambda
{
struct AU_LIFETIME(a) G { std::string_view AU_IN(a) r; explicit G(std::string_view AU_IN(a) x) : r(x) {} ~G() { char c = r[0]; } auto n() const -> int { return 1; } };
auto attack() -> int { std::string s = lng(); int k = G(s).n() + [&s] { s = "a"; s.reserve(1000); return 1; }(); return k; }
} // namespace dropck_temp_lambda

namespace dropck_param_order
{
struct AU_LIFETIME(a) G { std::string_view AU_IN(a) r; explicit G(std::string_view AU_IN(a) x) : r(x) {} G(const G &) = default; auto operator=(const G &) -> G & = default; ~G() { char c = r[0]; } };
auto f(G g, std::string s) -> int { g = G(s); return 1; }
auto attack() -> int { return f(G("abc"), lng()); }
} // namespace dropck_param_order
