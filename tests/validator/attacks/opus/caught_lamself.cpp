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

namespace lamself_returns_ref_twice
{
template<class F> auto g(const F &f) -> int { const int &r = f(); f(); f(); return r; }
auto attack() -> int { std::vector<int> v(1); auto l = [&v]() -> const int & { v.push_back(1); return v[0]; }; return g(l); }
} // namespace lamself_returns_ref_twice

namespace lamself_each_reenter
{
struct S { std::vector<int> v; S() : v(1) {} template<class F> auto each(const F &f) const -> int { const int &r = v[0]; f(); return r; } };
auto attack() -> int { S s; return s.each([&s] { s.v.push_back(1); s.v.push_back(1); }); }
} // namespace lamself_each_reenter

namespace lamself_each_reenter_free
{
template<class F> auto each(const std::vector<int> &v, const F &f) -> int { const int &r = v[0]; f(); return r; }
auto attack() -> int { std::vector<int> v(1); return each(v, [&v] { v.push_back(1); v.push_back(1); }); }
} // namespace lamself_each_reenter_free

namespace lamself_setter
{
struct AU_LIFETIME(a) H { std::string_view AU_IN(a) v; auto setter() { return [this](std::string_view s) { v = s; }; } };
auto attack() -> int { H h{"a"}; { std::string t = lng(); auto l = h.setter(); l(t); } return h.v[1]; }
} // namespace lamself_setter

namespace lamself_this_store
{
struct AU_LIFETIME(a) H { std::string_view AU_IN(a) v; void set(std::string_view s) { auto l = [this](std::string_view x) { v = x; }; l(s); } };
auto attack() -> int { H h{"a"}; { std::string t = lng(); h.set(t); } return h.v[1]; }
} // namespace lamself_this_store

namespace lamself_returned_setter
{
auto mk(std::string_view &o) { return [&o](std::string_view s) { o = s; }; }
auto attack() -> int { std::string_view o = "a"; { std::string t = lng(); mk(o)(t); } return o[1]; }
} // namespace lamself_returned_setter

namespace lamself_in_vector
{
auto attack() -> int { std::string_view o = "a"; auto l = [&o](std::string_view s) { o = s; }; std::optional<decltype(l)> v(std::move(l)); { std::string t = lng(); (*v)(t); } return o[1]; }
} // namespace lamself_in_vector

namespace lamself_recursion
{
auto attack() -> int { std::vector<int> v(1); auto f = [&v](const auto &self, int n) -> int { const int &r = v[0]; if (n > 0) { v.push_back(1); self(self, n - 1); } return r; }; return f(f, 3); }
} // namespace lamself_recursion

namespace lamself_recursion2
{
auto attack() -> int { std::vector<int> v(1); auto f = [&v](const auto &self, int n) -> int { if (n == 0) { v.push_back(1); return 0; } const int &r = v[0]; self(self, n - 1); return r; }; return f(f, 1); }
} // namespace lamself_recursion2

namespace lamself_mutable_state
{
auto attack() -> int { auto l = [v = std::string_view("abc")](std::string_view s) mutable { auto old = v; v = s; return old; }; { std::string t = lng(); l(t); } return l("x")[1]; }
} // namespace lamself_mutable_state

namespace lamself_init_ref
{
struct AU_LIFETIME(a) H { std::string_view AU_IN(a) v; };
auto attack() -> int { H h{"a"}; { std::string t = lng(); auto l = [&r = h.v](std::string_view s) { r = s; }; l(t); } return h.v[1]; }
} // namespace lamself_init_ref

namespace lamself_init_ref_elem
{
auto attack() -> int { std::vector<int> v(1); auto l = [&r = v[0]] { return r; }; v.push_back(1); v.push_back(1); return l(); }
} // namespace lamself_init_ref_elem

namespace lamself_nested_write
{
auto attack() -> int { std::vector<int> v(1); const int &r = v[0]; auto l = [&] { auto m = [&] { v.push_back(1); v.push_back(1); }; m(); }; l(); return r; }
} // namespace lamself_nested_write

namespace lamself_temp_iife
{
auto attack() -> int { std::vector<int> v(1); const int &r = v[0]; [&v] { v.push_back(1); v.push_back(1); }(); return r; }
} // namespace lamself_temp_iife

namespace lamself_move_lambda
{
auto attack() -> int { std::string_view o = "a"; { std::string t = lng(); auto l = [&t] { return std::string_view(t); }; auto m = std::move(l); o = m(); } return o[1]; }
} // namespace lamself_move_lambda

namespace lamself_discarded_generic
{
auto attack() -> int { std::vector<int> v(1); const int &r = v[0]; auto l = [&v](auto x) { if constexpr (sizeof(x) == 4) { v.push_back(x); v.push_back(x); } }; l(1L); l(1); return r; }
} // namespace lamself_discarded_generic

namespace lamself_struct_holding_lambda_in_vector
{
template<class F> struct H { F f; explicit H(F x) : f(std::move(x)) {} auto get() const -> const int & { return f(); } };
auto attack() -> int { std::vector<int> v(1); auto l = [&v]() -> const int & { v.push_back(1); return v[0]; }; H<decltype(l)> h(std::move(l)); const int &a = h.get(); h.get(); h.get(); return a; }
} // namespace lamself_struct_holding_lambda_in_vector
