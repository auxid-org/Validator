// Accepted by the checker with 0 errors, but wrong: inherited string constructor.
//
// The rule is also skipped when the constructor is inherited.
#include <auxid/validator.hpp>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>
AU_PROFILE(strict);

struct P : std::string { using std::string::basic_string; };
int main() { P p("abc", 100); return p[50]; }
