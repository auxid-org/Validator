// No AU_PROFILE here, because --profile=strict covers the header with the macros too.
#include <auxid/validator.hpp>

#include <filesystem>

using Files = std::filesystem::directory_iterator; // Strict does not know its rules, so only trusted code may use it.

AU_NEEDS_TRUSTED("it is not at the end") AU_TRUSTED("the caller promises it") auto advance(Files &it) -> void
{
  AU_REQUIRES(it != Files());
  AU_ASSERT(it != Files());
  ++it;
}
