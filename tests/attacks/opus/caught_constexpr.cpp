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

namespace constexpr_ifc
{
template<class T> auto f(const T &AU_IN(a) x, const T &AU_IN(b) y) -> const T &AU_IN(a) { if constexpr (sizeof(T) > 4) return y; else return x; }
auto attack() -> int { std::string a = "a"; const std::string &r = f(a, lng()); return r[1]; }
} // namespace constexpr_ifc

namespace constexpr_fn
{
constexpr auto f(const int &x) -> const int & { return x; }
auto attack() -> int { const int &r = f(3); return r; }
} // namespace constexpr_fn
