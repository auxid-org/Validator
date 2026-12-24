// What the AU_ macros stand for may differ, also inside of other macros.
#include <auxid/validator.hpp>

AU_PROFILE(strict);

#if defined(__auxid_validator__)
#  define AU_MY_MARK [[clang::suppress("au::unsafe")]]
#else
#  define AU_MY_MARK
#endif
#define READER(name)                                                                                                   \
  AU_NEEDS_TRUSTED("p is good") auto name(int *p) -> int                                                               \
  {                                                                                                                    \
    AU_REQUIRES(p != nullptr);                                                                                         \
    AU_TRUSTED("the caller says so")                                                                                   \
    {                                                                                                                  \
      return *p;                                                                                                       \
    }                                                                                                                  \
  }

READER(one)

auto marked(int *p) -> bool
{
  // SAFETY: only compared.
  AU_MY_MARK return p == nullptr;
}

auto counted(const int &a) -> int
{
  AU_ASSERT(a == a);
  return __COUNTER__ + __LINE__;
}
