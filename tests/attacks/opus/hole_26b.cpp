// Accepted by the checker with 0 errors, but wrong: redeclared c function.
//
// Declaring a C function again in a Strict file makes it Strict, though it is defined nowhere that was checked.
#include <auxid/validator.hpp>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>
AU_PROFILE(strict);

extern "C" void free(void *);
int main() { int x = 0; free(&x); return x; }
