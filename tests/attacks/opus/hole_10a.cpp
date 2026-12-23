// Accepted by the checker with 0 errors, but wrong: unique ptr to const from address.
//
// "Nothing says who owns this pointer" is only reported for pointers that allow writing.
#include <auxid/validator.hpp>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>
AU_PROFILE(strict);

int main() { const int x = 1; const std::unique_ptr<const int> p(&x); return *p; }
