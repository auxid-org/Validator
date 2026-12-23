// A bounded arena, split the way Rigid C++ recommends: the arithmetic is Strict and proven, and only the
// step from a number to a pointer is trusted.

#pragma once

#include <auxid/validator.hpp>

#include <cstdint>
#include <optional>

AU_PROFILE(strict);

namespace arena
{
  // Where a block goes. All offsets are from the start of the buffer, which is at address `base`.
  struct Slot
  {
    uint64_t start;
    uint64_t end;
  };

  // Finds room for `size` bytes aligned to `align`, after the first `used` bytes of a buffer of `length`.
  // Returns nothing when the block does not fit.
  auto place(uint64_t base, uint64_t length, uint64_t used, uint64_t size, uint64_t align) -> std::optional<Slot>;
} // namespace arena
