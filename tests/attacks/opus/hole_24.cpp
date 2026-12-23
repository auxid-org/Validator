// Accepted by the checker with 0 errors, but wrong: delete through base without virtual destructor.
//
// unique_ptr<D> converts to unique_ptr<B>, which deletes a B that is not one, at an address nobody allocated.
#include <auxid/validator.hpp>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>
AU_PROFILE(strict);

struct A { int a; A() : a(1) {} }; struct B { int b; B() : b(2) {} }; struct D : A, B { };
int main() { const std::unique_ptr<B> p = std::make_unique<D>(); return p->b; }
