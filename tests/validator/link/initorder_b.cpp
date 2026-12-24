#include "io.hpp"
AU_PROFILE(trusted, "sets up the globals");
static auto five() -> const int & { static const int n = 5; return n; }
extern const int g_cached = first(); // runs before g_ref has its value
extern const Ref g_ref = {five()};
