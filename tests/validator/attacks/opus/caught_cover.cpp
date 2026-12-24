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

namespace cover_friend_template
{
template<class T> struct S { T t; explicit S(T x) : t(x) {} friend auto bad(const S &s, const int *p) -> int { return *p; } };
auto attack() -> int { S<int> s(1); return bad(s, nullptr); }
} // namespace cover_friend_template

namespace cover_friend_plain
{
struct S { friend auto bad(const S &s, const int *p) -> int { return *p; } };
auto attack() -> int { S s; return bad(s, nullptr); }
} // namespace cover_friend_plain

namespace cover_member_template
{
template<class T> struct S { template<class U> auto bad(const U *p) const -> int { return *p; } };
auto attack() -> int { S<int> s; return s.bad(static_cast<const int *>(nullptr)); }
} // namespace cover_member_template

namespace cover_member_template_ool
{
template<class T> struct S { template<class U> auto bad(const U *p) const -> int; };
template<class T> template<class U> auto S<T>::bad(const U *p) const -> int { return *p; }
auto attack() -> int { S<int> s; const int *q = nullptr; return s.bad(q); }
} // namespace cover_member_template_ool

namespace cover_nested_class_template
{
template<class T> struct S { struct I { template<class U> struct J { auto bad(const U *p) const -> int { return *p; } }; }; };
auto attack() -> int { S<int>::I::J<int> s; const int *q = nullptr; return s.bad(q); }
} // namespace cover_nested_class_template

namespace cover_abbreviated
{
auto bad(const auto *p) -> int { return *p; }
auto attack() -> int { const int *q = nullptr; return bad(q); }
} // namespace cover_abbreviated

namespace cover_from_lambda
{
template<class T> auto bad(const T *p) -> int { return *p; }
auto attack() -> int { return [] { const int *q = nullptr; return bad(q); }(); }
} // namespace cover_from_lambda

namespace cover_only_from_global_lambda
{
template<class T> auto bad(const T *p) -> int { return *p; }
constexpr auto gl = [](const int *q) { return bad(q); };
auto attack() -> int { return gl(nullptr); }
} // namespace cover_only_from_global_lambda

namespace cover_explicit_inst
{
template<class T> auto bad(const T *p) -> int { return *p; }
template auto bad<int>(const int *) -> int;
auto attack() -> int { const int *q = nullptr; return bad(q); }
} // namespace cover_explicit_inst

namespace cover_explicit_spec
{
template<class T> auto bad(const T *p) -> int { return 0; }
template<> auto bad<int>(const int *p) -> int { return *p; }
auto attack() -> int { const int *q = nullptr; return bad(q); }
} // namespace cover_explicit_spec

namespace cover_spec_member
{
template<class T> struct S { auto bad(const T *p) const -> int { return 0; } };
template<> auto S<int>::bad(const int *p) const -> int { return *p; }
auto attack() -> int { S<int> s; return s.bad(nullptr); }
} // namespace cover_spec_member

namespace cover_conv_op
{
struct S { const int *p; operator int() const { return *p; } };
auto attack() -> int { S s{nullptr}; int x = s; return x; }
} // namespace cover_conv_op

namespace cover_default_arg_deref
{
auto f(const int *p, int n = [](const int *q) { return *q; }(nullptr)) -> int { return n; }
auto attack() -> int { return f(nullptr); }
} // namespace cover_default_arg_deref

namespace cover_nsdmi_template
{
template<class T> struct AU_LIFETIME(a) S { std::string_view AU_IN(a) v = T(48, 't'); };
auto attack() -> int { S<std::string> s; return s.v[1]; }
} // namespace cover_nsdmi_template

namespace cover_nsdmi_template_ptr
{
template<class T> auto bad(const T *p) -> int { return *p; }
template<class T> struct S { int n = bad<T>(nullptr); };
auto attack() -> int { S<int> s; return s.n; }
} // namespace cover_nsdmi_template_ptr

namespace cover_var_template
{
template<class T> const std::string_view gv = T(48, 't');
auto attack() -> int { return gv<std::string>[1]; }
} // namespace cover_var_template

namespace cover_static_member_template
{
template<class T> struct S { static inline const std::string_view gv = T(48, 't'); };
auto attack() -> int { return S<std::string>::gv[1]; }
} // namespace cover_static_member_template

namespace cover_inherited_ctor
{
struct B { int n; explicit B(const int *p) : n(*p) {} }; struct D : B { using B::B; };
auto attack() -> int { D d(nullptr); return d.n; }
} // namespace cover_inherited_ctor

namespace cover_consteval_if
{
auto attack() -> int { if constexpr (true) { const int *p = nullptr; return *p; } return 0; }
} // namespace cover_consteval_if

namespace cover_generic_lambda_default
{
auto attack() -> int { auto l = [](auto x, int y = 0) { const int *p = nullptr; return *p + x + y; }; return l(1); }
} // namespace cover_generic_lambda_default

namespace cover_lambda_in_ctor_init
{
struct S { int n; S() : n([] { const int *p = nullptr; return *p; }()) {} };
auto attack() -> int { S s; return s.n; }
} // namespace cover_lambda_in_ctor_init

namespace cover_ool_rename
{
template<class T> struct Box { T v; explicit Box(T x) : v(x) {} void set(T x); };
template<class U> void Box<U>::set(U x) { v = x; }
auto attack() -> int { Box<std::string_view> b("a"); b.set(lng()); return b.v[1]; }
} // namespace cover_ool_rename

namespace cover_fwd_rename
{
template<class T> struct Box;
template<class U> struct Box { U v; explicit Box(U x) : v(x) {} void set(U x) { v = x; } auto get() const -> U { return v; } };
auto attack() -> int { Box<std::string_view> b("a"); b.set(lng()); return b.get()[1]; }
} // namespace cover_fwd_rename

namespace cover_unnamed_tparam
{
template<class, class U> struct Box { U v; explicit Box(U x) : v(x) {} auto get() const -> U { return v; } };
auto attack() -> int { Box<std::string_view, std::string_view> b(lng()); return b.get()[1]; }
} // namespace cover_unnamed_tparam

namespace cover_nttp_lambda
{
template<auto F> auto call() -> int { return F(nullptr); }
auto attack() -> int { return call<[](const int *p) -> int { return *p; }>(); }
} // namespace cover_nttp_lambda

namespace cover_requires_expr
{
auto attack() -> int { if (requires { 1; }) { const int *p = nullptr; return *p; } return 0; }
} // namespace cover_requires_expr

namespace cover_trailing_static
{
struct S { static auto bad(const int *p) -> int { return *p; } };
auto attack() -> int { S s; return s.bad(nullptr); }
} // namespace cover_trailing_static
