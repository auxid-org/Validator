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

namespace iter_push_in_for
{
auto attack() -> int { std::vector<int> v{1,2}; for (int x : v) { v.push_back(x); } return 0; }
} // namespace iter_push_in_for

namespace iter_push_in_for_break_inner
{
auto attack() -> int { std::vector<int> v{1,2}; for (int x : v) { v.push_back(x); for (int i = 0; i < 1; ++i) { break; } } return 0; }
} // namespace iter_push_in_for_break_inner

namespace iter_push_then_continue
{
auto attack() -> int { std::vector<int> v{1,2}; int n = 0; for (int x : v) { v.push_back(x); if (n++ < 1) continue; break; } return 0; }
} // namespace iter_push_then_continue

namespace iter_ref_kept
{
auto attack() -> int { std::vector<int> v{1,2}; const int *p = nullptr; const int &q = v[0]; for (const int &x : v) { if (x == 2) break; } v.clear(); return q; }
} // namespace iter_ref_kept

namespace iter_vec_vec_inner
{
auto attack() -> int { std::vector<std::vector<int>> v{{1},{2}}; for (auto &x : v) { for (int y : x) { x.push_back(y); x.push_back(y);} } return 0; }
} // namespace iter_vec_vec_inner

namespace iter_vec_vec_outer
{
auto attack() -> int { std::vector<std::vector<int>> v{{1},{2}}; for (auto &x : v) { for (int y : x) { v.clear(); } } return 0; }
} // namespace iter_vec_vec_outer

namespace iter_user_begin_end
{
struct R { std::vector<int> v; R():v(3){} auto begin() const -> const int * { AU_TRUSTED("x") { return v.data(); } } auto end() const -> const int * { AU_TRUSTED("x") { return v.data() + v.size(); } } };
auto attack() -> int { R r; int n = 0; for (int x : r) { r.v.clear(); r.v.push_back(1); n += x; } return n; }
} // namespace iter_user_begin_end

namespace iter_user_iter
{
struct It { int i; auto operator*() const -> int { return i; } auto operator++() -> It & { ++i; return *this; } auto operator!=(const It &o) const -> bool { return i != o.i; } };
struct R { auto begin() const -> It { return It{0}; } auto end() const -> It { return It{4}; } };
auto attack() -> int { R r; std::vector<int> v(2); int n = 0; for (int x : r) { const int &q = v[0]; v.push_back(x); n += q; } return n; }
} // namespace iter_user_iter

namespace iter_user_iter_borrow
{
struct AU_LIFETIME(a) It { const std::vector<int> &AU_IN(a) r; int i; auto operator*() const -> const int &AU_IN(a) { return r[i]; } auto operator++() -> It & { ++i; return *this; } auto operator!=(const It &o) const -> bool { return i != o.i; } };
struct R { std::vector<int> v; R():v(3){} auto begin() const -> It { return It{v, 0}; } auto end() const -> It { return It{v, 3}; } };
auto attack() -> int { R r; int n = 0; for (const int &x : r) { r.v.push_back(1); n += x; } return n; }
} // namespace iter_user_iter_borrow

namespace iter_string_for
{
auto attack() -> int { std::string s = lng(); int n = 0; for (char &c : s) { s = "a"; n += c; } return n; }
} // namespace iter_string_for

namespace iter_assign_in_for
{
auto attack() -> int { std::vector<int> s(100); int n = 0; for (int &c : s) { std::vector<int> t; s = t; n += c; } return n; }
} // namespace iter_assign_in_for

namespace iter_array_views
{
auto attack() -> int { std::string_view a[2] = {"a", "b"}; { std::string s = lng(); a[1] = s; } return a[1][1]; }
} // namespace iter_array_views

namespace iter_array_views_loop
{
auto attack() -> int { std::string_view a[2] = {"a", "b"}; { std::string s = lng(); for (auto &x : a) x = s; } return a[1][1]; }
} // namespace iter_array_views_loop

namespace iter_array_2d
{
auto attack() -> int { std::string_view a[2][2] = {{"a", "b"},{"a","b"}}; { std::string s = lng(); a[1][0] = s; } return a[1][0][1]; }
} // namespace iter_array_2d

namespace iter_array_oob
{
auto attack() -> int { int a[2] = {1,2}; return a[2]; }
} // namespace iter_array_oob

namespace iter_array_uninit
{
auto attack() -> int { int a[2]; return a[1]; }
} // namespace iter_array_uninit

namespace iter_array_ref_param
{
auto f(const int (&a)[3]) -> const int & { return a[2]; }
auto attack() -> int { const int &r = f({1,2,3}); return r; }
} // namespace iter_array_ref_param

namespace iter_array_decay
{
auto attack() -> int { const int *p; { int a[2] = {1,2}; p = a; } return p == nullptr; }
} // namespace iter_array_decay
