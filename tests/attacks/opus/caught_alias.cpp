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

namespace alias_args
{
void f(std::vector<int> &v, const int &x) { v.push_back(1); v.push_back(x); v.push_back(x); }
auto attack() -> int { std::vector<int> v(1); f(v, v[0]); return 0; }
} // namespace alias_args

namespace alias_args2
{
void f(std::vector<int> &v, std::vector<int> &w) { int &r = v[0]; w.push_back(1); w.push_back(1); r = 1; }
auto attack() -> int { std::vector<int> v(1); f(v, v); return 0; }
} // namespace alias_args2

namespace alias_member_this
{
struct S { std::vector<int> v; S():v(1){} void add(const int &x) { v.push_back(1); v.push_back(1); v.push_back(x); } };
auto attack() -> int { S s; s.add(s.v[0]); return 0; }
} // namespace alias_member_this

namespace alias_order_eval2
{
auto grow(std::vector<int> &v) -> int { v.push_back(1); v.push_back(1); return 1; }
auto sum(const int &a, int b) -> int { return a + b; }
auto attack() -> int { std::vector<int> v(1); return sum(v[0], grow(v)); }
} // namespace alias_order_eval2

namespace alias_order_eval3
{
auto grow(std::vector<int> &v) -> int { v.push_back(1); v.push_back(1); return 1; }
auto sum(int b, const int &a) -> int { return a + b; }
auto attack() -> int { std::vector<int> v(1); return sum(grow(v), v[0]); }
} // namespace alias_order_eval3

namespace alias_order_eval_op
{
auto grow(std::vector<int> &v) -> int { v.push_back(1); v.push_back(1); return 1; }
auto attack() -> int { std::vector<int> v(1); v[0] += grow(v); int x = v[0] + grow(v); return x; }
} // namespace alias_order_eval_op

namespace alias_order_move
{
auto f(std::unique_ptr<int> p, int x) -> int { return x; }
auto attack() -> int { auto p = std::make_unique<int>(1); return f(std::move(p), *p); }
} // namespace alias_order_move

namespace alias_order_move2
{
auto f(int x, std::unique_ptr<int> p) -> int { return x; }
auto attack() -> int { auto p = std::make_unique<int>(1); return f(*p, std::move(p)); }
} // namespace alias_order_move2

namespace alias_push_self_elem
{
auto attack() -> int { std::vector<std::string> v{lng()}; v.push_back(v[0]); v.push_back(std::move(v[0])); return v[2][1]; }
} // namespace alias_push_self_elem

namespace alias_assign_self_elem
{
auto attack() -> int { std::vector<std::vector<int>> v(1); v[0].push_back(1); std::vector<int> &r = v[0]; v.clear(); return r[0]; }
} // namespace alias_assign_self_elem

namespace alias_nested_assign
{
struct N { std::unique_ptr<N> next; int n; };
auto attack() -> int { N a{nullptr, 1}; a.next = std::make_unique<N>(N{nullptr, 2}); a.next->next = std::make_unique<N>(N{nullptr,3}); N &r = *a.next; a = std::move(*a.next); return r.n; }
} // namespace alias_nested_assign

namespace alias_list_pop
{
struct N { std::unique_ptr<N> next; int n; };
auto attack() -> int { auto a = std::make_unique<N>(N{nullptr, 1}); a->next = std::make_unique<N>(N{nullptr, 2}); const N &r = *a->next; a = std::move(a->next); return r.n; }
} // namespace alias_list_pop

namespace alias_owner_kill
{
struct S { std::unique_ptr<int> p; S():p(std::make_unique<int>(3)){} auto go(std::unique_ptr<S> &o) -> int { o.reset(); return *p; } };
auto attack() -> int { auto s = std::make_unique<S>(); return s->go(s); }
} // namespace alias_owner_kill

namespace alias_self_assign_op
{
struct S { std::vector<int> v; S():v(1){} auto operator=(const S &o) -> S & { v.clear(); v.push_back(o.v[0]); return *this; } S(const S&)=default; };
auto attack() -> int { S s; s = s; return 0; }
} // namespace alias_self_assign_op

namespace alias_ref_to_optional
{
auto attack() -> int { std::optional<std::string> o = lng(); const std::string &r = *o; o = std::nullopt; return r[1]; }
} // namespace alias_ref_to_optional

namespace alias_ref_to_optional_reset
{
auto attack() -> int { std::optional<std::string> o = lng(); const char &r = (*o)[1]; o.reset(); return r; }
} // namespace alias_ref_to_optional_reset

namespace alias_localref
{
void f(std::vector<int> &a, std::vector<int> &b) { int &r = a[0]; b.push_back(1); b.push_back(1); r = 1; }
auto attack() -> int { std::vector<int> v(1); auto &r = v; f(r, v); return 0; }
} // namespace alias_localref

namespace alias_const_mut
{
auto f(const std::vector<int> &a, std::vector<int> &b) -> int { const int &r = a[0]; b.push_back(1); b.push_back(1); return r; }
auto attack() -> int { std::vector<int> v(1); auto &r = v; const auto &c = r; return f(c, r); }
} // namespace alias_const_mut

namespace alias_unique_elem
{
void f(std::unique_ptr<int> &p, int &x) { p.reset(); x = 1; }
auto attack() -> int { auto p = std::make_unique<int>(1); f(p, *p); return 0; }
} // namespace alias_unique_elem

namespace alias_conditional
{
void f(std::vector<int> &a, std::vector<int> &b) { int &r = a[0]; b.push_back(1); b.push_back(1); r = 1; }
auto attack() -> int { std::vector<int> v(1); std::vector<int> w(1); bool c = v.size() == 1; f(c ? v : w, v); return 0; }
} // namespace alias_conditional
