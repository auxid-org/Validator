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

namespace lambda_ret_ref_capture
{
auto f() { int x = 5; return [&x] { return x; }; }
auto attack() -> int { return f()(); }
} // namespace lambda_ret_ref_capture

namespace lambda_ret_ref_default
{
auto f() { std::string x = "tttttttttttttttttttttttttttttttttttttt"; return [&] { return x[1]; }; }
auto attack() -> int { return f()(); }
} // namespace lambda_ret_ref_default

namespace lambda_init_capture_view
{
auto f() { std::string x = "tttttttttttttttttttttttttttttttttttttt"; return [v = std::string_view(x)] { return v[1]; }; }
auto attack() -> int { return f()(); }
} // namespace lambda_init_capture_view

namespace lambda_nested
{
auto f() { std::string x = "tttttttttttttttttttttttttttttttttttttt"; return [&] { return [&] { return x[1]; }; }(); }
auto attack() -> int { return f()(); }
} // namespace lambda_nested

namespace lambda_copy_capture_returns_ref
{
auto attack() -> int { const std::string &r = [s = std::string("tttttttttttttttttttttttttttttttttttttt")]() -> const std::string & { return s; }(); return r[1]; }
} // namespace lambda_copy_capture_returns_ref

namespace lambda_generic_store
{
auto attack() -> int { std::string_view o = "a"; auto set = [&o](const auto &s) { o = s; }; { std::string t = "ttttttttttttttttttttttttttttttttttttttttt"; set(t); } return o[1]; }
} // namespace lambda_generic_store

namespace lambda_param_store
{
auto attack() -> int { std::string_view o = "a"; auto set = [&o](std::string_view s) { o = s; }; { std::string t = "ttttttttttttttttttttttttttttttttttttttttt"; set(t); } return o[1]; }
} // namespace lambda_param_store

namespace lambda_invalidate_through
{
auto attack() -> int { std::vector<int> v{1}; int &r = v[0]; auto g = [&v] { v.push_back(1); v.push_back(1); v.push_back(1);}; g(); return r; }
} // namespace lambda_invalidate_through

namespace lambda_invalidate_through2
{
auto attack() -> int { std::vector<int> v{1}; auto g = [&v] { v.push_back(1); v.push_back(1); v.push_back(1);}; int &r = v[0]; g(); return r; }
} // namespace lambda_invalidate_through2

namespace lambda_mutable_own
{
auto attack() -> int { auto g = [v = std::vector<int>{1}]() mutable -> int & { v.push_back(1); return v[0]; }; int &r = g(); g(); g(); return r; }
} // namespace lambda_mutable_own

namespace lambda_in_template
{
template<class F> struct Holder { F f; explicit Holder(F x) : f(x) {} auto call() const { return f(); } };
auto mk() { std::string x = "tttttttttttttttttttttttttttttttttttttt"; auto l = [&x] { return x[1]; }; return Holder<decltype(l)>(l); }
auto attack() -> int { return mk().call(); }
} // namespace lambda_in_template

namespace lambda_this_capture
{
struct S { std::string s = "ttttttttttttttttttttttttttttttttttttttttt"; auto l() const { return [this] { return s[1]; }; } };
auto attack() -> int { auto l = S().l(); return l(); }
} // namespace lambda_this_capture

namespace lambda_star_this
{
struct S { std::string s = "ttttttttttttttttttttttttttttttttttttttttt"; auto l() const { return [*this]() -> const std::string & { return s; }; } };
auto attack() -> int { S s; const std::string &r = s.l()(); return r[1]; }
} // namespace lambda_star_this

namespace lambda_static_ret
{
auto attack() -> int { auto f = [](const std::string &s) -> std::string_view { return s; }; std::string_view v = f(std::string("tttttttttttttttttttttttttttttttttttttttttttt")); return v[1]; }
} // namespace lambda_static_ret

namespace lambda_ret_lambda_param
{
auto mk(const std::string &s) { return [&s] { return s[1]; }; }
auto attack() -> int { auto l = mk(std::string("tttttttttttttttttttttttttttttttttttttttttttt")); return l(); }
} // namespace lambda_ret_lambda_param

namespace lambda_move_captured_then_use
{
auto attack() -> int { auto p = std::make_unique<int>(1); auto l = [q = std::move(p)] { return *q; }; return *p + l(); }
} // namespace lambda_move_captured_then_use

namespace lambda_move_inside_twice
{
auto attack() -> int { auto p = std::make_unique<int>(1); auto l = [q = std::move(p)]() mutable { auto z = std::move(q); return *z; }; l(); return l(); }
} // namespace lambda_move_inside_twice

namespace lambda_move_ref_captured
{
auto attack() -> int { auto p = std::make_unique<int>(1); auto l = [&p]() { auto z = std::move(p); return *z; }; l(); return *p; }
} // namespace lambda_move_ref_captured
