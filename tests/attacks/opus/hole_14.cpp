// Accepted by the checker with 0 errors, but wrong: range for begin end unrelated.
//
// Pointers from begin() and end() are followed because "this loop is known to stop at end()". Nothing checks that they
// belong together. All of this is Strict.
#include <auxid/validator.hpp>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>
AU_PROFILE(strict);

struct R { std::vector<int> v; R() : v(3) {} auto begin() const -> const int * { return v.data(); } auto end() const -> const int * { return nullptr; } };
int main() { R r; int n = 0; for (const int x : r) n |= x; return n; }
