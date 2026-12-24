// Trusted functions that take a raw pointer without saying what it has to be.
#include <auxid/validator.hpp>
#include <cstdlib>
#include <cstring>

AU_PROFILE(strict);

struct Point
{
  int x;
};

AU_TRUSTED("wrong") auto reads(const int *p) -> int { return *p; }                    // expect: missing-mark
AU_TRUSTED("wrong") auto member(const Point *p) -> int { return p->x; }               // expect: missing-mark
AU_TRUSTED("wrong") auto text(const char *p) -> std::size_t { return std::strlen(p); } // expect: missing-mark
AU_TRUSTED("wrong") auto indexes(const int *p) -> int { return p ? p[1] : 0; }        // expect: missing-mark
AU_TRUSTED("wrong") auto counts(const int p[4]) -> int { return p[3]; }               // expect: missing-mark
AU_TRUSTED("wrong") auto walks(const char *p) -> const char * { return p == nullptr ? p : p + 1; } // expect: missing-mark

// AU_REQUIRES does nothing in an ordinary build.
AU_TRUSTED("wrong") auto required(const int *p) -> int // expect: missing-mark
{
  AU_REQUIRES(p != nullptr);
  return *p;
}

template<typename T> AU_TRUSTED("wrong") auto second(const T *p) -> T { return p[1]; } // expect: missing-mark

// Right: null is checked, or the function says what it needs.
AU_TRUSTED("null is checked") auto compared(const int *p) -> int { return p == nullptr ? 0 : *p; }
AU_TRUSTED("null is checked") auto tested(const Point *p) -> int { return p ? p->x : 0; }
AU_TRUSTED("null is checked") auto negated(const int *p) -> int
{
  if (!p)
    return 0;
  return *p;
}
AU_TRUSTED("the text ends") auto marked_text(AU_NULL_TERMINATED const char *p) -> std::size_t { return std::strlen(p); }
AU_NEEDS_TRUSTED("p has two values") AU_TRUSTED("the caller") auto marked(const int *p) -> int { return p[1]; }
AU_TRUSTED("the caller") auto marked_there(AU_NEEDS_TRUSTED("p has two values") const int *p) -> int { return p[1]; }
AU_TRUSTED("only looks at the address") auto address(const int *p) -> bool { return p != nullptr; }
// Strict code cannot pass a pointer to something that can be changed.
AU_TRUSTED("Strict cannot call it") auto frees(void *p) -> void { std::free(p); }

namespace
{
  // Nobody else can call these, so they only matter if Strict code does.
  AU_TRUSTED("only outer calls it") auto inner(const int *p) -> int { return *p; }
  AU_TRUSTED("wrong") auto called(const int *p) -> int { return *p; } // expect: missing-mark
} // namespace
AU_TRUSTED("x is there") auto outer(const int &x) -> int { return inner(&x); }

auto uses() -> int
{
  const int x = 1;
  return called(&x) > second(&x) ? 1 : 0;
}

auto passes_one() -> int
{
  const int x = 1;
  return marked(&x); // expect: needs-trusted
}

// The mark counts at the parameter too.
auto passes_one_there() -> int
{
  const int x = 1;
  return marked_there(&x); // expect: needs-trusted
}
