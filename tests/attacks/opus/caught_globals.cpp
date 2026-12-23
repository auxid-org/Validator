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

namespace globals_static_mut
{
struct S { static inline std::string g; };
auto attack() -> int { std::string_view v = S::g; S::g = lng(); return v[0]; }
} // namespace globals_static_mut

namespace globals_static_local_mut
{
auto f() -> int { static std::vector<int> v{1}; const int &r = v[0]; v.push_back(1); return r; }
auto attack() -> int { return f(); }
} // namespace globals_static_local_mut

namespace globals_const_view_global
{
const std::string_view g_v = lng();
auto attack() -> int { return g_v[1]; }
} // namespace globals_const_view_global

namespace globals_const_ref_global
{
auto mk(const std::string &s) -> const std::string & { return s; }
const std::string &g_v = mk(lng());
auto attack() -> int { return g_v[1]; }
} // namespace globals_const_ref_global

namespace globals_init_order
{
struct S { static const std::string b; static const char a; };
extern const std::string g_b;
const char g_a = g_b[0];
const std::string g_b = lng();
auto attack() -> int { return g_a; }
} // namespace globals_init_order

namespace globals_init_order_fn
{
extern const std::string g_b;
auto rd() -> char { return g_b[0]; }
const char g_a = rd();
const std::string g_b = lng();
auto attack() -> int { return g_a; }
} // namespace globals_init_order_fn

namespace globals_const_unique
{
const std::unique_ptr<int> g = std::make_unique<int>(1);
auto attack() -> int { int &a = *g; const int &b = *g; a = 2; return b; }
} // namespace globals_const_unique

namespace globals_const_unique_vec
{
const std::unique_ptr<std::vector<int>> g = std::make_unique<std::vector<int>>(3);
auto attack() -> int { const int &b = (*g)[0]; g->push_back(1); g->push_back(1); return b; }
} // namespace globals_const_unique_vec

namespace globals_const_struct_unique_vec
{
struct S { std::unique_ptr<std::vector<int>> p; S():p(std::make_unique<std::vector<int>>()){ p->push_back(1);} auto g() const -> std::vector<int> & { return *p; } };
auto attack() -> int { const S s; const int &b = s.g()[0]; s.g().push_back(1); s.g().push_back(1); return b; }
} // namespace globals_const_struct_unique_vec

namespace globals_const_param_unique
{
void grow(const std::unique_ptr<std::vector<int>> &p) { p->push_back(1); p->push_back(1);}
auto attack() -> int { const auto p = std::make_unique<std::vector<int>>(1); const int &b = (*p)[0]; grow(p); return b; }
} // namespace globals_const_param_unique
