// Accepted by the checker with 0 errors, but wrong: unique ptr inherited constructor.
//
// Nor when the constructor is inherited.
#include <auxid/validator.hpp>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>
AU_PROFILE(strict);

struct P : std::unique_ptr<int> { using std::unique_ptr<int>::unique_ptr; };
int main() { int x = 1; P p(&x); return *p; }
