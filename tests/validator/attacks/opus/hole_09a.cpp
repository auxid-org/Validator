// Accepted by the checker with 0 errors, but wrong: make unique string length.
//
// The pointer rule of std::string is not applied when make_unique, optional or pair builds the string.
#include <auxid/validator.hpp>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>
AU_PROFILE(strict);

int main() { const auto p = std::make_unique<std::string>("abc", 100); return (*p)[50]; }
