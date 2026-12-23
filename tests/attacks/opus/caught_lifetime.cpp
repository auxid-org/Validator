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

namespace lifetime_ret_local_view
{
auto f() -> std::string_view AU_IN(static) { std::string s = "looooooooooooooooooooooooooooong"; return s; }
auto attack() -> int { return f()[3]; }
} // namespace lifetime_ret_local_view

namespace lifetime_elided_two
{
struct S { std::string a = "aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa"; auto get(const std::string &o) const -> const std::string & { return o; } };
auto attack() -> int { S s; std::string_view v = s.get(std::string("bbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbb")); return v[2]; }
} // namespace lifetime_elided_two

namespace lifetime_class_static_mix
{
struct AU_LIFETIME(a) H { std::string_view AU_IN(a) v; auto set(std::string_view AU_IN(a) x) -> void { v = x; } };
auto attack() -> int { H h{"x"}; { std::string t = "ttttttttttttttttttttttttttttttttttttt"; h.set(t); } return h.v[1]; }
} // namespace lifetime_class_static_mix

namespace lifetime_member_no_annot_on_param
{
struct AU_LIFETIME(a) H { std::string_view AU_IN(a) v; auto set(std::string_view x) -> void { v = x; } };
auto attack() -> int { H h{"x"}; { std::string t = "ttttttttttttttttttttttttttttttttttttt"; h.set(t); } return h.v[1]; }
} // namespace lifetime_member_no_annot_on_param

namespace lifetime_vector_of_views
{
auto attack() -> int { std::vector<std::string_view> vs; { std::string t = "ttttttttttttttttttttttttttttttttttttt"; vs.push_back(t); } return vs[0][1]; }
} // namespace lifetime_vector_of_views

namespace lifetime_optional_of_view
{
auto attack() -> int { std::optional<std::string_view> o; { std::string t = "ttttttttttttttttttttttttttttttttttttt"; o = t; } return (*o)[1]; }
} // namespace lifetime_optional_of_view

namespace lifetime_pair_of_view
{
auto attack() -> int { std::pair<std::string_view,int> o{"a",1}; { std::string t = "ttttttttttttttttttttttttttttttttttttt"; o.first = t; } return o.first[1]; }
} // namespace lifetime_pair_of_view

namespace lifetime_ptr_to_view_out
{
void out(std::string_view &o, const std::string &s) { o = s; }
auto attack() -> int { std::string_view o; { std::string t = "ttttttttttttttttttttttttttttttttttttt"; out(o, t); } return o[1]; }
} // namespace lifetime_ptr_to_view_out

namespace lifetime_swap_views
{
void sw(std::string_view AU_IN(a) &x, std::string_view AU_IN(b) &y) { std::swap(x, y); }
auto attack() -> int { std::string_view o="a"; { std::string t = "ttttttttttttttttttttttttttttttttttttt"; std::string_view p=t; sw(o, p); } return o[1]; }
} // namespace lifetime_swap_views

namespace lifetime_vector_in_param
{
void add(std::vector<std::string_view> &v, std::string_view s) { v.push_back(s); }
auto attack() -> int { std::vector<std::string_view> o; { std::string t = "ttttttttttttttttttttttttttttttttttttt"; add(o, t); } return o[0][1]; }
} // namespace lifetime_vector_in_param
