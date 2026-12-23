// Accepted by the checker with 0 errors, but wrong: library converts view.
//
// The same for a class that borrows the string_view variable itself.
#include <auxid/validator.hpp>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>
AU_PROFILE(strict);

struct AU_LIFETIME(a) R { const std::string_view AU_IN(a) &AU_IN(a) r; R(const std::string_view AU_IN(a) &AU_IN(a) x) : r(x) {} };
int main() { std::vector<std::string_view> v{"abc"}; std::optional<R> p(v[0]); v.push_back("a"); v.push_back("b"); return (*p).r[0]; }
