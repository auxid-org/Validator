// Accepted by the checker with 0 errors, but wrong: vector from two pointers.
//
// vector(first, last) and vector::assign(first, last) accept any two pointers, and read between them.
#include <auxid/validator.hpp>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>
AU_PROFILE(strict);

int main() { const int a = 1; const int b = 2; const std::vector<int> v(&a, &b); return v.size(); }
