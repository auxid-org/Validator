#include <auxid/validator.hpp>
AU_PROFILE(strict);
#pragma pack(push, 1)
struct P { char c = 0; int x = 0; };
#pragma pack(pop)
auto bump(int &r) -> void { r += 1; }
auto main() -> int { P p; bump(p.x); return p.x - 1; }
