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

namespace loop_swap_borrow
{
auto attack() -> int { std::vector<int> v(1); std::vector<int> w(1); const int *p = nullptr; for (int i = 0; i < 3; ++i) { const int &r = v[0]; v.push_back(i); if (i == 2) return r; } return p == nullptr; }
} // namespace loop_swap_borrow

namespace loop_opt_store
{
auto attack() -> int { std::optional<std::string_view> keep; for (int i = 0; i < 3; ++i) { if (keep.has_value()) return (*keep)[1]; std::string s = lng(); keep = s; } return 0; }
} // namespace loop_opt_store

namespace loop_nested_label
{
auto attack() -> int { std::string_view k = "a"; for (int i = 0; i < 2; ++i) for (int j = 0; j < 2; ++j) { if (i + j == 2) return k[1]; std::string s = lng(); if (j == 1) { k = s; break; } } return k[1]; }
} // namespace loop_nested_label

namespace loop_switch_continue
{
auto attack() -> int { std::string_view k = "a"; for (int i = 0; i < 3; ++i) { std::string s = lng(); switch (i) { case 0: k = s; continue; case 1: return k[1]; default: break; } } return 0; }
} // namespace loop_switch_continue

namespace loop_range_in_range_break
{
auto attack() -> int { std::vector<int> v(3); for (const int &x : v) { while (true) { v.push_back(1); break; } if (x == 4) return x; } return 0; }
} // namespace loop_range_in_range_break

namespace loop_moved_second
{
auto attack() -> int { std::vector<std::unique_ptr<int>> v; auto p = std::make_unique<int>(1); for (int i = 0; i < 2; ++i) v.push_back(std::move(p)); return *v[1]; }
} // namespace loop_moved_second

namespace loop_moved_reassign_cond
{
auto attack() -> int { auto p = std::make_unique<int>(1); int n = 0; for (int i = 0; i < 3; ++i) { n += *p; auto q = std::move(p); if (i == 0) p = std::make_unique<int>(2); } return n; }
} // namespace loop_moved_reassign_cond
