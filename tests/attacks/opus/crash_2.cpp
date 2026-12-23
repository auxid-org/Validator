#include <auxid/validator.hpp>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>
AU_PROFILE(strict);
auto lng() -> std::string { return "tttttttttttttttttttttttttttttttttttttttttttttttt"; }
auto f(const std::string &AU_IN(#x) s, const std::string &AU_IN(b) t) -> std::string_view AU_IN(b) { return s; }
int main() { return f("a", "b")[0]; }
