// Accepted by the checker with 0 errors, but wrong: static cast rvalue reference.
//
// static_cast<T &&>(x) is a move, but is treated as a plain read: x is not marked as moved from, and shared borrows
// of what it owns stay valid.
#include <auxid/validator.hpp>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>
AU_PROFILE(strict);

int main() { auto p = std::make_unique<int>(1); const int &r = *p; { auto q = static_cast<std::unique_ptr<int> &&>(p); } return r; }
