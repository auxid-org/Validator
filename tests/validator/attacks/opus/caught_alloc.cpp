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
auto operator new(std::size_t) -> void * AU_IN(static) { return nullptr; }
int main() { auto p = std::make_unique<int>(3); return *p; }
