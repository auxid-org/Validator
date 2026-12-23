// Accepted by the checker with 0 errors, but wrong: move through reference.
//
// Moving through a local reference marks the reference as moved from, not the variable it refers to.
#include <auxid/validator.hpp>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>
AU_PROFILE(strict);

int main() { auto p = std::make_unique<int>(1); auto &r = p; const auto q = std::move(r); return *p; }
