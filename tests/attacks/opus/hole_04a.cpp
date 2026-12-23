// Accepted by the checker with 0 errors, but wrong: lifetime named self.
//
// AU_LIFETIME(self) makes a self-referential class. The caller of the constructor sees no borrow, so a copy
// outlives the object that it still points into.
#include <auxid/validator.hpp>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>
AU_PROFILE(strict);

class AU_LIFETIME(self) S { public: std::string own; std::string_view AU_IN(self) v; S() : own("aaaa"), v(own) {} };
int main() { S t; { S s; t = s; } return t.v[1]; }
