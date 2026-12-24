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

namespace ptr_to_ref_ptr
{
void f(const int *AU_IN(a) &p, const int &AU_IN(a) x) { p = &x; }
auto attack() -> int { const int *p = nullptr; { int x = 1; f(p, x); } return p == nullptr; }
} // namespace ptr_to_ref_ptr

namespace ptr_member_ptr
{
struct S { int n; S() : n(1) {} };
auto attack() -> int { int S::*p = nullptr; S s; return s.*p; }
} // namespace ptr_member_ptr

namespace ptr_fn_ptr
{
auto f() -> int { return 1; }
auto attack() -> int { int (*p)() = nullptr; return p(); }
} // namespace ptr_fn_ptr

namespace ptr_fn_ref
{
auto f() -> int { return 1; }
auto attack() -> int { auto &p = f; return p() - 1; }
} // namespace ptr_fn_ref

namespace ptr_subscript
{
auto attack() -> int { const std::vector<int> v(1); const int *p = v.data(); return p[50]; }
} // namespace ptr_subscript

namespace ptr_arrow
{
struct S { int n; }; auto attack() -> int { const S *p = nullptr; return p->n; }
} // namespace ptr_arrow

namespace ptr_string_data_view
{
auto attack() -> int { std::string_view v = "abc"; std::string_view w = v.substr(0, 1); std::string s(w.data()); return s[2]; }
} // namespace ptr_string_data_view

namespace ptr_new_delete
{
auto attack() -> int { int *p = new int(1); delete p; return *p; }
} // namespace ptr_new_delete

namespace ptr_placement
{
auto attack() -> int { std::string s = lng(); s.~basic_string(); return 0; }
} // namespace ptr_placement
