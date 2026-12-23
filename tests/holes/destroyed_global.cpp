#include <auxid/validator.hpp>
AU_PROFILE(strict);
#include <string>
extern const std::string name;
struct Last { ~Last(); };
const Last last{};
constinit const std::string name{"abc"};
Last::~Last() { if (name.size() == 4) return; }
auto main() -> int { return 0; }
