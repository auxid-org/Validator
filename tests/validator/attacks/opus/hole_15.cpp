// Accepted by the checker with 0 errors, but wrong: range for end changes range.
//
// end() runs after begin(), but is never evaluated by the checker. Here it frees what begin() returned a borrow of.
#include <auxid/validator.hpp>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>
AU_PROFILE(strict);

struct AU_LIFETIME(a) It { const int &AU_IN(a) r; int i; auto operator*() const -> int { return r; } auto operator++() -> It AU_IN(a) & { ++i; return *this; } auto operator!=(const It &o) const -> bool { return i != 3; } };
struct R { std::vector<int> v; int d; R() : v(3), d(0) {} auto begin() const -> It { return It{v[0], 0}; } auto end() -> It { v.clear(); v.reserve(100); return It{d, 3}; } };
int main() { R r; int n = 0; for (const int x : r) n |= x; return n; }
