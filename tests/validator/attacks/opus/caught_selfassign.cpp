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

namespace selfassign_optional_nullopt_field
{
struct N { std::unique_ptr<N> next; std::string s; N() : s(lng()) {} };
auto attack() -> int { auto n = std::make_unique<N>(); n->next = std::make_unique<N>(); n->next->next = std::make_unique<N>(); *n = std::move(*n->next); return n->s[1]; }
} // namespace selfassign_optional_nullopt_field

namespace selfassign_fn_ref
{
struct N { std::unique_ptr<N> next; std::string s; N() : s(lng()) {} };
void pop(N &n) { auto m = std::move(n.next); }
auto attack() -> int { N n; n.next = std::make_unique<N>(); pop(n); return 0; }
} // namespace selfassign_fn_ref
