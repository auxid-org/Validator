// Accepted by the checker with 0 errors, but wrong: field overwritten with dead borrow.
//
// Assigning to a whole variable checks that what it held is alive, because its destructor may run. Assigning to a
// member does not. (The endless loop only keeps w itself from being destroyed, which would be reported.)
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
struct AU_LIFETIME(a) W { std::optional<G> AU_IN(a) g; };
int main() { W w{std::nullopt}; { std::string s = lng(); w.g = G(s); } w.g = std::nullopt; while (true) {} }
