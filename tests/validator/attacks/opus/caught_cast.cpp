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

namespace cast_down
{
struct B { int a; }; struct D : B { int b; }; auto f(const B &b) -> int { return static_cast<const D &>(b).b; }
auto attack() -> int { B b{1}; return f(b); }
} // namespace cast_down

namespace cast_down_value
{
struct B { virtual ~B() = default; }; struct D : B { int b; D() : b(1) {} };
auto attack() -> int { std::unique_ptr<B> b = std::make_unique<B>(); auto &r = static_cast<D &>(*b); return r.b; }
} // namespace cast_down_value

namespace cast_fn_style_rref
{
auto attack() -> int { using R = std::unique_ptr<int> &&; auto p = std::make_unique<int>(1); auto q = R(p); return *p; }
} // namespace cast_fn_style_rref

namespace cast_static_fwd
{
template<class T> auto take(T &&x) -> std::unique_ptr<int> { return std::unique_ptr<int>(static_cast<T &&>(x)); }
auto attack() -> int { auto p = std::make_unique<int>(1); const int &r = *p; { auto q = take(static_cast<std::unique_ptr<int> &&>(p)); } return r; }
} // namespace cast_static_fwd

namespace cast_rref_overload
{
struct S { std::unique_ptr<int> p; S() : p(std::make_unique<int>(1)) {} S(S &&o) : p(static_cast<std::unique_ptr<int> &&>(o.p)) {} };
auto attack() -> int { S s; const int &r = *s.p; { S t = static_cast<S &&>(s); } return r; }
} // namespace cast_rref_overload
