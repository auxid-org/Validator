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

namespace self_lifetime_self_copy
{
class AU_LIFETIME(self) S { public: std::string own; std::string_view AU_IN(self) v; S() : own(lng()), v(own) {} };
auto mk() -> std::vector<S> { std::vector<S> r; S s; r.push_back(s); return r; }
auto attack() -> int { std::unique_ptr<int> z; auto r = mk(); return r[0].v[1]; }
} // namespace self_lifetime_self_copy
