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

namespace ctor_uninit_unique
{
struct S { int a; S() = default; };
auto attack() -> int { auto s = std::make_unique_for_overwrite<S>(); return s->a; }
} // namespace ctor_uninit_unique

namespace ctor_uninit_vec_elem
{
struct S { int a; S() {} };
auto attack() -> int { std::vector<S> v; v.emplace_back(); return v[0].a; }
} // namespace ctor_uninit_vec_elem

namespace ctor_uninit_new_member_dflt
{
struct S { int a; int b = a; S() : a(1) {} };
auto attack() -> int { S s; return s.b; }
} // namespace ctor_uninit_new_member_dflt

namespace ctor_self_ref_init
{
struct S { const std::string &s; };
auto attack() -> int { const std::string &r = r; return r[0]; }
} // namespace ctor_self_ref_init

namespace ctor_self_view_member
{
class AU_LIFETIME(a) S { public: std::string own; std::string_view AU_IN(a) v; explicit S(std::string_view AU_IN(a) x) : own(lng()), v(own) {} };
auto attack() -> int { std::string_view o = "x"; { S s("x"); o = s.v; } return o[1]; }
} // namespace ctor_self_view_member

namespace ctor_self_view_in_self
{
class AU_LIFETIME(self) S { public: std::string own; std::string_view AU_IN(self) v; S() : own(lng()), v(own) {} };
auto attack() -> int { std::optional<S> o; { S s; o = std::move(s); } return (*o).v[1]; }
} // namespace ctor_self_view_in_self

namespace ctor_param_byval
{
class AU_LIFETIME(a) S { public: std::string_view AU_IN(a) v; explicit S(std::string x) : v(x) {} };
auto attack() -> int { S s("aaaaaaaaaa"); return s.v[1]; }
} // namespace ctor_param_byval

namespace ctor_delegating
{
class AU_LIFETIME(a) S { public: std::string_view AU_IN(a) v; explicit S(std::string_view AU_IN(a) x) : v(x) {} explicit S(int n) : S(std::string_view(lng())) {} };
auto attack() -> int { S s(1); return s.v[1]; }
} // namespace ctor_delegating

namespace ctor_dflt_member_init_tmp
{
struct AU_LIFETIME(a) S { std::string_view AU_IN(a) v = lng(); };
auto attack() -> int { S s; return s.v[1]; }
} // namespace ctor_dflt_member_init_tmp

namespace ctor_ref_member_paren
{
struct AU_LIFETIME(a) S { const std::string &AU_IN(a) v; };
auto attack() -> int { S s(lng()); return s.v[1]; }
} // namespace ctor_ref_member_paren

namespace ctor_ref_member_ctor_conv
{
struct AU_LIFETIME(a) S { const std::string &AU_IN(a) v; explicit S(const std::string &AU_IN(a) x) : v(x) {} };
auto attack() -> int { S s("aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa"); return s.v[1]; }
} // namespace ctor_ref_member_ctor_conv

namespace ctor_default_arg
{
struct AU_LIFETIME(a) S { std::string_view AU_IN(a) v; explicit S(int n, std::string_view AU_IN(a) x = lng()) : v(x) {} };
auto attack() -> int { S s(1); return s.v[1]; }
} // namespace ctor_default_arg
