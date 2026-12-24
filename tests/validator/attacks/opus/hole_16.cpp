// Accepted by the checker with 0 errors, but wrong: initializer list is not a borrow.
//
// std::initializer_list is in the model, but not as something that borrows its array.
#include <auxid/validator.hpp>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>
AU_PROFILE(strict);

auto f() -> std::initializer_list<int> { return {1, 2, 3}; }
int main() { const std::vector<int> v(f()); return v[1]; }
