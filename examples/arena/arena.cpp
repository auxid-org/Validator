#include "arena.hpp"

AU_PROFILE(strict);

namespace arena
{
  auto is_power_of_two(uint64_t n) -> bool
  {
    return n != 0 && (n & (n - 1)) == 0;
  }

  auto place(uint64_t base, uint64_t length, uint64_t used, uint64_t size, uint64_t align) -> std::optional<Slot>
  {
    AU_REQUIRES(is_power_of_two(align));
    AU_REQUIRES(used <= length);
    AU_REQUIRES(base <= base + length); // The buffer does not wrap around the address space.
    AU_ENSURES(slot, !slot.has_value() || used <= slot->start);
    AU_ENSURES(slot, !slot.has_value() || (slot->start <= slot->end && slot->end <= length));
    AU_ENSURES(slot, !slot.has_value() || slot->end - slot->start == size);
    AU_ENSURES(slot, !slot.has_value() || ((base + slot->start) & (align - 1)) == 0);
    AU_PROVEN;

    const uint64_t misalignment = (base + used) & (align - 1);
    const uint64_t padding = (align - misalignment) & (align - 1);
    const uint64_t left = length - used;
    if (padding > left || size > left - padding)
      return std::nullopt;
    const uint64_t start = used + padding;
    return Slot{start, start + size};
  }
} // namespace arena
