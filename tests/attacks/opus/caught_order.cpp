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

namespace order_compound_string
{
auto grow(std::string &v, std::string &AU_IN(t) t) -> std::string &AU_IN(t) { v = "a"; v.reserve(1000); return t; }
auto attack() -> int { std::string v = lng(); std::string_view w = v; std::string t; grow(v, t) += w; return t[1]; }
} // namespace order_compound_string

namespace order_subscript_assign_view
{
auto attack() -> int { std::vector<std::string> v{lng()}; std::vector<std::string_view> w{"a"}; auto k = [&v]() -> int { v.clear(); return 0; }; w[k()] = v[0]; return w[0][1]; }
} // namespace order_subscript_assign_view

namespace order_ctor_init_list
{
struct S { std::vector<int> v; const int n; explicit S(std::vector<int> &w) : v(w), n(w[0]) { w.clear(); } };
auto attack() -> int { std::vector<int> w(1); const int &r = w[0]; S s(w); w.reserve(100); return r; }
} // namespace order_ctor_init_list

namespace order_brace_args
{
struct P { int a; int b; };
auto grow(std::vector<int> &v) -> int { v.push_back(1); v.push_back(1); return 1; }
auto attack() -> int { std::vector<int> v(1); const int &r = v[0]; P p{grow(v), r}; return p.b; }
} // namespace order_brace_args

namespace order_brace_ref
{
struct AU_LIFETIME(a) P { const int &AU_IN(a) a; int b; };
auto grow(std::vector<int> &v) -> int { v.push_back(1); v.push_back(1); return 1; }
auto attack() -> int { std::vector<int> v(1); P p{v[0], grow(v)}; return p.a; }
} // namespace order_brace_ref

namespace order_cond_expr
{
auto grow(std::vector<int> &v) -> bool { v.push_back(1); v.push_back(1); return true; }
auto attack() -> int { std::vector<int> v(1); const int &r = v[0]; return grow(v) ? r : 0; }
} // namespace order_cond_expr

namespace order_member_assign_grow
{
struct S { std::vector<std::string> v; S() : v(1) {} auto grow() -> std::string { v.push_back("a"); v.push_back("b"); return "c"; } };
auto attack() -> int { S s; std::string &r = s.v[0]; r = s.grow(); return 0; }
} // namespace order_member_assign_grow

namespace order_method_obj_arg
{
struct S { int n; S() : n(1) {} auto get(int k) const -> int { return n + k; } };
auto grow(std::vector<S> &v) -> int { v.push_back(S()); v.push_back(S()); return 1; }
auto attack() -> int { std::vector<S> v(1); return v[0].get(grow(v)); }
} // namespace order_method_obj_arg
