// Accepted by the checker with 0 errors, but wrong: static field assigned.
//
// The same for assignment, even in a method whose parameter has no annotation.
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

struct H { std::string_view AU_IN(static) v; void set(std::string_view x) { v = x; } };
int main() { H h{"a"}; h.set(lng()); return h.v[1]; }
