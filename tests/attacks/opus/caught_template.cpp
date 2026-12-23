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

namespace template_spec_drop
{
template<class T> struct Box { T v; explicit Box(T x):v(x){} auto get() const -> T { return v; } };
template<> struct Box<int> { int v; explicit Box(int x):v(x){} auto get() const -> int { return v; } };
template<class T> auto mk(const T &t) -> Box<const T &> { return Box<const T &>(t); }
auto attack() -> int { const int &r = mk(std::string("ttttttttttttttttttttttttttttttttttttttttttt")).get()[2] == 't' ? 1 : 2; return r; }
} // namespace template_spec_drop

namespace template_box_ref_dangle
{
template<class T> struct Box { T v; explicit Box(T x):v(x){} auto get() const -> T { return v; } };
auto attack() -> int { std::optional<Box<std::string_view>> b; { std::string t = "ttttttttttttttttttttttttttttttttttttt"; b = Box<std::string_view>(t); } return (*b).get()[1]; }
} // namespace template_box_ref_dangle

namespace template_variadic
{
template<class... T> auto last(const T &...t) -> const auto & { return (t, ...); }
auto attack() -> int { const std::string &s = last(std::string("a"), std::string("ttttttttttttttttttttttttttttttttttttttt")); return s[1]; }
} // namespace template_variadic

namespace template_partial_spec_ptr
{
template<class T> struct Tr { static auto pick(T x, T y) -> T { return x; } };
template<class T> struct Tr<const T &> { static auto pick(const T &AU_IN(a) x, const T &AU_IN(b) y) -> const T &AU_IN(b) { return y; } };
auto attack() -> int { std::string a="a"; const std::string &s = Tr<const std::string &>::pick(a, std::string("ttttttttttttttttttttttttttttttttttttttt")); return s[1]; }
} // namespace template_partial_spec_ptr

namespace template_default_arg_type
{
template<class T, class U = std::string_view> struct P { U u; explicit P(U x):u(x){} };
auto attack() -> int { std::optional<P<int>> b; { std::string t = "ttttttttttttttttttttttttttttttttttttt"; b = P<int>(t); } return (*b).u[1]; }
} // namespace template_default_arg_type

namespace template_type_alias_member
{
template<class T> struct Al { using type = const T &; };
template<class T> auto id(typename Al<T>::type x) -> typename Al<T>::type { return x; }
auto attack() -> int { const std::string &s = id<std::string>(std::string("ttttttttttttttttttttttttttttttttttttttt")); return s[1]; }
} // namespace template_type_alias_member

namespace template_class_static_fn
{
template<class T> struct Al { static auto id(T x) -> T { return x; } };
auto attack() -> int { const std::string &s = Al<const std::string &>::id(std::string("ttttttttttttttttttttttttttttttttttttttt")); return s[1]; }
} // namespace template_class_static_fn
