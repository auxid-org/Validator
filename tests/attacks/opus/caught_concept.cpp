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

namespace concept_constrained
{
template<class T> concept C = requires(T t) { t.size(); };
auto f(const C auto &x) -> const auto & { return x; }
auto attack() -> int { const auto &r = f(lng()); return r[1]; }
} // namespace concept_constrained

namespace concept_overload
{
template<class T> auto f(const T &x, const T &y) -> const T &AU_IN(z) { return x; }
auto attack() -> int { std::string a = "a"; const std::string &r = f(a, lng()); return r[1]; }
} // namespace concept_overload
