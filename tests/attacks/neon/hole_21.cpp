// Hole 21: Uninitialized class and aggregate members are accepted (UB [basic.indet]).
// In Checker::declare() (src/borrow.cpp:2748), a default-initialized struct like `PlainAgg p;`
// has a non-null implicit CXXConstructExpr init, and Finder skips defaulted constructors
// (line 3698). In user-defined constructors (lines 3570-3608), Checker::run() never checks
// that all fields are initialized or that member initializers / ctor body don't read
// uninitialized fields. Reading indeterminate values (and especially uninitialized bool/pointer)
// is undefined behavior in C++.
#include <auxid/validator.hpp>

AU_PROFILE(strict);

struct PlainAgg
{
  bool flag;
  int x;
};

struct CtorInitOrder
{
  int b;
  int a;
  CtorInitOrder() : a(42), b(a)
  {
  }
};

struct OmittedField
{
  int a;
  int b;
  OmittedField() : a(1)
  {
  }
};

auto hole_agg() -> int
{
  PlainAgg p;
  return p.flag ? p.x : 0;
}

auto hole_order() -> int
{
  CtorInitOrder c;
  return c.b;
}

auto hole_omitted() -> int
{
  OmittedField o;
  return o.b;
}

auto main() -> int
{
  return hole_agg() + hole_order() + hole_omitted();
}
