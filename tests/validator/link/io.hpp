#pragma once
#include <auxid/validator.hpp>
AU_PROFILE(strict);
struct Ref { const int &AU_IN(static) r; };
extern const Ref g_ref;
extern const int g_cached;
auto first() -> int;
