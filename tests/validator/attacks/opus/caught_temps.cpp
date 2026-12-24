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

namespace temps_default_arg_fn
{
auto f(const std::string &s = lng()) -> const std::string & { return s; }
auto attack() -> int { const std::string &s = f(); return s[1]; }
} // namespace temps_default_arg_fn

namespace temps_conditional
{
auto attack() -> int { bool c = lng().empty(); const std::string e = "a"; std::string_view v = c ? e : lng(); return v[1]; }
} // namespace temps_conditional

namespace temps_conditional_view
{
auto attack() -> int { bool c = lng().empty(); std::string_view v = c ? std::string_view("abc") : std::string_view(lng()); return v[1]; }
} // namespace temps_conditional_view

namespace temps_comma
{
auto attack() -> int { int i = 0; std::string_view v = (i = 1, lng()); return v[1]; }
} // namespace temps_comma

namespace temps_substr
{
auto attack() -> int { std::string_view v = std::string_view(lng()).substr(1); return v[1]; }
} // namespace temps_substr

namespace temps_string_substr
{
auto attack() -> int { std::string s = lng(); std::string_view v = s.substr(1); return v[1]; }
} // namespace temps_string_substr

namespace temps_plus
{
auto attack() -> int { std::string s = lng(); std::string_view v = s + "a"; return v[1]; }
} // namespace temps_plus

namespace temps_ext_member
{
struct S { std::string s; S():s(lng()){} auto ref() const -> const std::string & { return s; } };
auto attack() -> int { const std::string &a = S().s; const std::string &b = S().ref(); return b[1] + a[1]; }
} // namespace temps_ext_member

namespace temps_rangefor
{
struct S { std::vector<int> s; S():s(){ s.push_back(1); } auto ref() const -> const std::vector<int> & { return s; } };
auto attack() -> int { int n = 0; for (int x : S().ref()) n += x; return n; }
} // namespace temps_rangefor

namespace temps_rangefor_opt
{
auto mk() -> std::optional<std::vector<int>> { std::vector<int> v{1,2}; return v; }
auto attack() -> int { int n = 0; for (int x : *mk()) n += x; return n; }
} // namespace temps_rangefor_opt

namespace temps_rangefor_value
{
auto mk() -> std::optional<std::vector<int>> { std::vector<int> v{1,2}; return v; }
auto attack() -> int { int n = 0; for (int x : mk().value()) n += x; return n; }
} // namespace temps_rangefor_value

namespace temps_move_ref
{
auto attack() -> int { std::string &&r = std::move(lng()); return r[1]; }
} // namespace temps_move_ref

namespace temps_value_or
{
auto attack() -> int { std::optional<std::string> o; const std::string &r = o.value_or(lng()); std::string_view v = o.value_or(lng()); return v[1]+r[1]; }
} // namespace temps_value_or

namespace temps_if_init
{
auto attack() -> int { if (std::string_view v = lng(); !v.empty()) return v[1]; return 0; }
} // namespace temps_if_init

namespace temps_make_pair
{
auto attack() -> int { std::pair<std::string_view, int> p{lng(), 1}; return p.first[1]; }
} // namespace temps_make_pair

namespace temps_pair_ref
{
auto attack() -> int { std::pair<const std::string &, int> p{lng(), 1}; return p.first[1]; }
} // namespace temps_pair_ref

namespace temps_init_list_vec
{
auto attack() -> int { std::vector<std::string_view> p{lng(), "a"}; return p[0][1]; }
} // namespace temps_init_list_vec

namespace temps_const_ref_conv
{
auto attack() -> int { const std::string_view &p = std::string_view(lng()); return p[1]; }
} // namespace temps_const_ref_conv

namespace temps_int_conv
{
auto id(const long &x) -> const long & { return x; }
auto attack() -> int { int i = 4; const long &l = id(i); return l; }
} // namespace temps_int_conv

namespace temps_int_conv_field
{
struct AU_LIFETIME(a) S { const long &AU_IN(a) v; explicit S(const long &AU_IN(a) x) : v(x) {} };
auto attack() -> int { int i = 4; S s(i); return s.v; }
} // namespace temps_int_conv_field

namespace temps_cstr_static
{
auto f() -> const std::string &AU_IN(static) { return "aaaa"; }
auto attack() -> int { return f()[0]; }
} // namespace temps_cstr_static

namespace temps_static_local
{
auto f() -> const std::string &AU_IN(static) { static const std::string s = lng(); return s; }
auto attack() -> int { return f()[0]; }
} // namespace temps_static_local

namespace temps_span_initlist
{
auto attack() -> int { std::span<const int> s = std::vector<int>{1,2,3}; return s[0]; }
} // namespace temps_span_initlist

namespace temps_rvalue_param_ret
{
auto f(std::string &&s) -> const std::string & { return s; }
auto attack() -> int { const std::string &r = f(lng()); return r[1]; }
} // namespace temps_rvalue_param_ret

namespace temps_view_of_move
{
auto attack() -> int { std::string_view v = "a"; { std::string s = lng(); v = std::move(s); } return v[1]; }
} // namespace temps_view_of_move

namespace temps_ret_byval_param
{
auto f(std::string s) -> std::string_view AU_IN(static) { return s; }
auto attack() -> int { return f(lng())[1]; }
} // namespace temps_ret_byval_param

namespace temps_arrow_chain
{
struct S { std::string s; S() : s(lng()) {} }; struct W { std::unique_ptr<S> p; W() : p(std::make_unique<S>()) {} auto operator->() -> std::unique_ptr<S> & { return p; } };
auto attack() -> int { const std::string &r = W()->s; return r[1]; }
} // namespace temps_arrow_chain

namespace temps_ptr_compare
{
auto attack() -> int { const std::string *p = nullptr; { std::string s = lng(); p = &s; } auto l = [&p] { return p == nullptr; }; return l(); }
} // namespace temps_ptr_compare
