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

namespace store_range_param
{
void f(std::vector<std::string_view> &v) { std::string s = lng(); for (auto &x : v) x = s; }
auto attack() -> int { std::vector<std::string_view> v{"a"}; f(v); return v[0][1]; }
} // namespace store_range_param

namespace store_nested_vec
{
auto attack() -> int { std::vector<std::vector<std::string_view>> vv(1); { std::string s = lng(); auto &in = vv[0]; in.push_back(s); } return vv[0][0][1]; }
} // namespace store_nested_vec

namespace store_swap_two_lifetimes
{
struct AU_LIFETIME(a) AU_LIFETIME(b) P { std::string_view AU_IN(a) x; std::string_view AU_IN(b) y; void sw() { auto t = x; x = y; y = t; } };
auto attack() -> int { P p{"a", "b"}; { std::string s = lng(); P q{"c", s}; q.sw(); p.x = q.x; } return p.x[1]; }
} // namespace store_swap_two_lifetimes

namespace store_nested_field
{
struct AU_LIFETIME(a) AU_LIFETIME(b) P { std::string_view AU_IN(a) x; std::string_view AU_IN(b) y; };
struct AU_LIFETIME(c) AU_LIFETIME(d) Q { P AU_IN(c) p; P AU_IN(d) q; };
auto attack() -> int { Q z{P{"a", "b"}, P{"c", "d"}}; { std::string s = lng(); z.q.x = s; } return z.q.x[1]; }
} // namespace store_nested_field

namespace store_min
{
auto attack() -> int { std::vector<int> v(1); int k = 9; const int &r = std::min(v[0], k); v.push_back(1); v.push_back(1); return r; }
} // namespace store_min

namespace store_opt_nested
{
auto attack() -> int { std::optional<std::optional<std::string_view>> o(std::optional<std::string_view>("a")); { std::string s = lng(); **o = s; } return (**o)[1]; }
} // namespace store_opt_nested

namespace store_ref_field_chain
{
struct AU_LIFETIME(a) P { const std::string &AU_IN(a) r; auto g() const -> const std::string &AU_IN(a) { return r; } };
auto attack() -> int { std::optional<std::string_view> o; { std::string s = lng(); P p{s}; o = p.g(); } return (*o)[1]; }
} // namespace store_ref_field_chain

namespace store_opt_ref_arrow
{
struct AU_LIFETIME(a) H { std::string_view AU_IN(a) v; };
auto attack() -> int { std::optional<H> o(H{"a"}); { std::string s = lng(); o->v = s; } return o->v[1]; }
} // namespace store_opt_ref_arrow

namespace store_setter_through_ref
{
struct AU_LIFETIME(a) H { std::string_view AU_IN(a) v; void set(std::string_view AU_IN(a) x) { v = x; } };
auto attack() -> int { std::vector<H> o; o.push_back(H{"a"}); { std::string s = lng(); auto &r = o[0]; r.set(s); } return o[0].v[1]; }
} // namespace store_setter_through_ref

namespace store_cond_target
{
auto attack() -> int { std::string_view a = "a"; std::string_view b = "b"; { std::string s = lng(); (s.empty() ? a : b) = s; } return b[1]; }
} // namespace store_cond_target

namespace store_array_field
{
struct AU_LIFETIME(a) H { std::string_view AU_IN(a) v[2]; };
auto attack() -> int { H h{{"a", "b"}}; { std::string s = lng(); h.v[1] = s; } return h.v[1][1]; }
} // namespace store_array_field

namespace store_array_field_init
{
struct AU_LIFETIME(a) H { std::string_view AU_IN(a) v[2]; };
auto attack() -> int { H h{{"a", lng()}}; return h.v[1][1]; }
} // namespace store_array_field_init

namespace store_ptr_view_mix
{
struct AU_LIFETIME(a) AU_LIFETIME(b) P { std::string_view AU_IN(a) x; std::string_view AU_IN(b) y; };
auto pick(const P &p) -> std::string_view { return p.y; }
auto attack() -> int { std::string_view r = "a"; { std::string s = lng(); P p{"a", s}; r = pick(p); } return r[1]; }
} // namespace store_ptr_view_mix

namespace store_ret_struct
{
struct AU_LIFETIME(a) AU_LIFETIME(b) P { std::string_view AU_IN(a) x; std::string_view AU_IN(b) y; };
auto mk(std::string_view AU_IN(c) x, std::string_view AU_IN(d) y) -> P AU_IN(c) { return P{x, y}; }
auto attack() -> int { return mk("a", lng()).y[1]; }
} // namespace store_ret_struct
