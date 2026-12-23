// Accepted by the checker with 0 errors, but wrong: copy child into parent.
//
// The same with a copy and a vector.
#include <auxid/validator.hpp>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>
AU_PROFILE(strict);

struct N { std::vector<N> kids; int k; N() : k(1) {} };
int main() { N n; n.kids.resize(1); n.kids[0].kids.resize(5); n = n.kids[0]; return n.kids[1].k; }
