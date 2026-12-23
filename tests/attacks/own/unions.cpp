#include <auxid/validator.hpp>
AU_PROFILE(strict);
class R { bool has; union { int a; const int *p; }; public: R() : has(false) {} auto get() const -> int { return a; } auto ptr() const -> int { return *this->p; } auto copy() const -> R { return *this; } };
auto f() -> int { R r; return r.get(); }
