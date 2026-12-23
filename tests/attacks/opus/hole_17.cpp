// Accepted by the checker with 0 errors, but wrong: destructor of moved from object.
//
// The destructor of a moved-from object still runs. This move is a copy, so g still holds the view, which is gone.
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

struct AU_LIFETIME(a) G { std::string_view AU_IN(a) r; explicit G(std::string_view AU_IN(a) x) : r(x) {} G(const G &) = default; auto operator=(const G &) -> G & = default; ~G() { const char c = r[0]; } };
int main() { G g("abc"); { std::string s = lng(); g = G(s); auto h = std::move(g); } return 0; }
