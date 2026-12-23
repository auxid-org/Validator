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

namespace range_user_iter_invalidate_body
{
struct AU_LIFETIME(a) It { const int &AU_IN(a) r; int i; auto operator*() const -> int { return r; } auto operator++() -> It AU_IN(a) & { ++i; return *this; } auto operator!=(const It &o) const -> bool { return i != 3; } };
struct R { std::vector<int> v; R() : v(3) {} auto begin() const -> It { return It{v[0], 0}; } auto end() const -> It { return It{v[0], 3}; } };
auto attack() -> int { R r; int n = 0; for (int x : r) { r.v.clear(); r.v.reserve(100); n |= x; } return n; }
} // namespace range_user_iter_invalidate_body

namespace range_iter_no_stop
{
struct AU_LIFETIME(a) It { const std::vector<int> &AU_IN(a) r; int i; auto operator*() const -> const int & { return r[i]; } auto operator++() -> void { ++i; } auto operator!=(const It &AU_IN(b) o) const -> bool { return true; } };
auto attack() -> int { return 0; }
} // namespace range_iter_no_stop
