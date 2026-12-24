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

namespace dtor_order_view
{
struct AU_LIFETIME(a) G { const std::string &AU_IN(a) r; int &AU_IN(a) o; };
auto attack() -> int { return 0; }
} // namespace dtor_order_view

namespace dtor_uses_borrow2
{
struct AU_LIFETIME(a) G { const std::vector<int> &AU_IN(a) r; explicit G(const std::vector<int> &AU_IN(a) x) : r(x) {} ~G() { if (r[0] == 3) std::abort(); } };
auto attack() -> int { std::vector<int> v{1}; G g(v); v.push_back(2); v.push_back(2); return 0; }
} // namespace dtor_uses_borrow2

namespace dtor_uses_borrow_moved
{
struct AU_LIFETIME(a) G { const std::vector<int> &AU_IN(a) r; explicit G(const std::vector<int> &AU_IN(a) x) : r(x) {} ~G() { if (r[0] == 3) std::abort(); } };
auto attack() -> int { std::vector<int> v(1); G g(v); auto w = std::move(v); return 0; }
} // namespace dtor_uses_borrow_moved

namespace dtor_view_in_pair
{
struct AU_LIFETIME(a) G { std::string_view AU_IN(a) r; explicit G(std::string_view AU_IN(a) x) : r(x) {} ~G() { if (r[0] == 3) std::abort(); } };
auto attack() -> int { std::pair<G,int> g{G("abc"),1}; std::string s = lng(); g.first = G(s); return 0; }
} // namespace dtor_view_in_pair

namespace dtor_lambda_wrapper
{
template<class F> struct Defer { F f; explicit Defer(F x) : f(std::move(x)) {} ~Defer() { f(); } };
auto attack() -> int { std::unique_ptr<int> o = std::make_unique<int>(1); auto l = [&o] { *o = 1; }; { Defer<decltype(l)> d(std::move(l)); auto q = std::move(o); } return 0; }
} // namespace dtor_lambda_wrapper

namespace dtor_temp_dies_before
{
struct AU_LIFETIME(a) G { std::string_view AU_IN(a) r; explicit G(std::string_view AU_IN(a) x) : r(x) {} ~G() { if (r[0] == 3) std::abort(); } };
auto f(const std::string &s) -> G { return G(s); }
auto attack() -> int { G g = f(lng()); return 0; }
} // namespace dtor_temp_dies_before

namespace dtor_member_order
{
struct AU_LIFETIME(a) G { std::string_view AU_IN(a) r; explicit G(std::string_view AU_IN(a) x) : r(x) {} ~G() { if (r[0] == 3) std::abort(); } };
class AU_LIFETIME(self) W { G AU_IN(self) g; std::string s; public: W() : g("abc"), s(lng()) { g = G(s); } };
auto attack() -> int { W w; return 0; }
} // namespace dtor_member_order
