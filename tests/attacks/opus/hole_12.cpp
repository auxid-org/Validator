// Accepted by the checker with 0 errors, but wrong: assignment operator keeps old borrow.
//
// M's assignment keeps what M held. W's own assignment calls it, but is assumed to replace every borrow in w.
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

struct AU_LIFETIME(a) M { std::string_view AU_IN(a) v; explicit M(std::string_view AU_IN(a) x) : v(x) {} M(const M &) = default; auto operator=(const M &AU_IN(b) o) -> M AU_IN(a) & { return *this; } };
struct AU_LIFETIME(a) W { M AU_IN(a) m; };
int main() { W s{M("abc")}; std::string t = lng(); W w{M(t)}; w = s; t = "a"; t.reserve(1000); return w.m.v[1]; }
