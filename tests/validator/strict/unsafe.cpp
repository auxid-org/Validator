// Auxid's AU_UNSAFE marks trusted code, and the SAFETY comment above it is the reason.
#include <auxid/validator.hpp>

#if defined(__auxid_validator__)
#  define AU_UNSAFE [[clang::suppress("au::unsafe")]]
#else
#  define AU_UNSAFE
#endif

AU_PROFILE(strict);

namespace unsafe
{
  auto read(const int *p) -> int // expect: missing-mark
  {
    // Any words before it are not part of the reason.
    // SAFETY: the caller passes a valid pointer,
    // for as long as this call lasts.
    AU_UNSAFE return *p; // reason: the caller passes a valid pointer, for as long as this call lasts.
  }

  auto local(const int *p) -> int
  {
    // SAFETY: as above.
    AU_UNSAFE const int x = *p; // reason: as above.
    return x;
  }

  // SAFETY: the whole function is trusted.
  AU_UNSAFE auto whole( // reason: the whole function is trusted.
      int *p) -> int // expect: missing-mark
  {
    return *p++;
  }

  auto no_comment(const int *p) -> int // expect: missing-mark
  {
    AU_UNSAFE return *p; // expect: trusted-reason
  }

  auto other_comment(const int *p) -> int // expect: missing-mark
  {
    // Reads the number.
    AU_UNSAFE return *p; // expect: trusted-reason
  }

  auto too_far(const int *p) -> int // expect: missing-mark
  {
    // SAFETY: this belongs to the first line only.
    AU_UNSAFE const int x = *p; // reason: this belongs to the first line only.
    AU_UNSAFE return *p + x; // expect: trusted-reason
  }

  // Outside the mark, nothing changes.
  auto unmarked(const int *p) -> int
  {
    // SAFETY: a comment alone does nothing.
    return *p; // expect: raw-pointer
  }
} // namespace unsafe
