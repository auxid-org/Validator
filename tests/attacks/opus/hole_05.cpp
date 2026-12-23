// Accepted by the checker with 0 errors, but wrong: constructor out parameter in self.
//
// A constructor's AU_IN(self) parameter lets it hand out a borrow of the new object. The call does not add the object
// to the lifetime "self", so the caller does not see it.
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

struct S { std::string own; explicit S(std::string_view AU_IN(self) &out) : own(lng()) { out = own; } };
int main() { std::string_view o = "a"; { S s(o); } return o[1]; }
