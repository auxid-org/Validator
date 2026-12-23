// Accepted by the checker with 0 errors, but wrong: library converts number.
//
// optional<R> built from an int inside the library calls R(const int &), which borrows the int. Only class arguments
// are assumed to be borrowed. pair, and value_or, do the same.
#include <auxid/validator.hpp>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>
AU_PROFILE(strict);

struct AU_LIFETIME(a) R { const int &AU_IN(a) r; R(const int &AU_IN(a) x) : r(x) {} };
int main() { std::vector<int> v(1); std::optional<R> p(v[0]); v.push_back(1); v.push_back(2); return (*p).r; }
