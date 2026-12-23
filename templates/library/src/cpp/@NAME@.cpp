module @NAME@;

namespace @NAME@
{
  auto twice(i32 value) -> i64
  {
    return static_cast<i64>(value) * 2;
  }
} // namespace @NAME@
