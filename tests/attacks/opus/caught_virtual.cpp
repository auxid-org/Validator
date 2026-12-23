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

namespace virtual_slice
{
struct B { virtual ~B() = default; virtual auto g(const std::string &AU_IN(a) x, const std::string &AU_IN(b) y) const -> const std::string &AU_IN(a) { return x; } };
struct D : B { auto g(const std::string &AU_IN(a) x, const std::string &AU_IN(b) y) const -> const std::string &AU_IN(b) override { return y; } };
auto attack() -> int { D d; const B &b = d; std::string a = "a"; const std::string &r = b.g(a, std::string("ttttttttttttttttttttttttttttttttttttttttt")); return r[1]; }
} // namespace virtual_slice

namespace virtual_derived_hidden_borrow
{
struct B { virtual ~B() = default; virtual auto f() const -> int { return 1; } };
struct AU_LIFETIME(a) D : B { std::string_view AU_IN(a) v; explicit D(std::string_view AU_IN(a) x) : v(x) {} auto f() const -> int override { return v[1]; } };
auto mk(const std::string &s) -> std::unique_ptr<B> { return std::make_unique<D>(s); }
auto attack() -> int { auto p = mk(std::string("ttttttttttttttttttttttttttttttttttttttttttttttt")); return p->f(); }
} // namespace virtual_derived_hidden_borrow

namespace virtual_derived_lambda_borrow
{
struct B { virtual ~B() = default; virtual auto f() const -> int { return 1; } };
template<class F> struct D : B { F v; explicit D(F x) : v(x) {} auto f() const -> int override { return v(); } };
auto mk(const std::string &s) -> std::unique_ptr<B> { auto l = [&s]() -> int { return s[1]; }; return std::make_unique<D<decltype(l)>>(l); }
auto attack() -> int { auto p = mk(std::string("ttttttttttttttttttttttttttttttttttttttttttttttt")); return p->f(); }
} // namespace virtual_derived_lambda_borrow

namespace virtual_base_ref_dangles
{
struct B { std::string s = "ttttttttttttttttttttttttttttttttttttttttttttttt"; }; struct D : B { auto me() const -> const B & { return *this; } };
auto attack() -> int { const B &b = D().me(); return b.s[1]; }
} // namespace virtual_base_ref_dangles
