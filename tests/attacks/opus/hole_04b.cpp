// Accepted by the checker with 0 errors, but wrong: lifetime named self member order.
//
// The same, with no copy: g is destroyed after s, and its destructor reads s.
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

struct AU_LIFETIME(a) G { std::string_view AU_IN(a) r; explicit G(std::string_view AU_IN(a) x) : r(x) {} ~G() { const char c = r[0]; } };
class AU_LIFETIME(self) W { public: G AU_IN(self) g; std::string s; W() : g("abc"), s(lng()) { g = G(s); } };
int main() { W w; return 0; }
