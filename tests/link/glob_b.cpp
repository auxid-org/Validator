#include "leg.hpp"
static auto mk() -> std::string_view { std::string s(100, 'x'); std::string_view v = s; return v; }
const std::string_view g_text = mk();
