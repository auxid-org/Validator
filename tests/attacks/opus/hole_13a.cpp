// Accepted by the checker with 0 errors, but wrong: assignment source destroyed by left side.
//
// The right side is a reference into v. Evaluating the left side reallocates v, and then the assignment reads it.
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

auto grow(std::vector<std::string> &v, std::string &AU_IN(t) t) -> std::string &AU_IN(t) { v.push_back("a"); v.push_back("b"); return t; }
int main() { std::vector<std::string> v{lng()}; std::string t; grow(v, t) = v[0]; return t[1]; }
