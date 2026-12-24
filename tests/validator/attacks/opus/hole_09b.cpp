// Accepted by the checker with 0 errors, but wrong: optional string from pointer.
//
// The same with an array that has no null at its end. A null pointer parameter is accepted too.
#include <auxid/validator.hpp>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>
AU_PROFILE(strict);

int main() { const char a[3] = {'a', 'b', 'c'}; const std::optional<std::string> o(a); return (*o)[2]; }
