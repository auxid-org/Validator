// Surprising false errors: valid, memory-safe C++20 code unexpectedly rejected in Strict mode.
#include <auxid/validator.hpp>
#include <string>
#include <string_view>
#include <utility>

AU_PROFILE(strict);

namespace false_errors
{
  // fe01: std::pair<string_view, string_view> merges slots on field assignment.
  // Assigning p.second = s2 conflates p.first and p.second (because eval_field only sets
  // field_slots for AU_LIFETIME classes, not class templates like std::pair), so using
  // p.first after s2 dies is wrongly rejected as dangling-borrow.
  auto fe01_pair_independent_fields() -> char
  {
    std::string s1 = "first";
    std::pair<std::string_view, std::string_view> p(s1, "static");
    {
      std::string s2 = "second";
      p.second = s2;
    }
    return p.first[0];
  }

  // fe02: Re-initializing a moved-from element of a C array never clears moved state.
  // assign() skips clearing m_state.moved when r.part is true (C array subscript), so
  // moving arr[0] and then assigning a fresh string to arr[0] still errors as use-after-move.
  auto fe02_array_reinit_after_move() -> size_t
  {
    std::string arr[2] = {"a", "b"};
    std::string moved = std::move(arr[0]);
    arr[0] = "c";
    return arr[0].size() + moved.size();
  }

  // fe03: Non-constant in-class default member initializer for std::string or std::vector.
  // Ordinary C++ classes with `std::string m_s = "hello";` or `std::vector<int> m_v{1, 2};`
  // are rejected with "only a constant can initialize a field here yet".
  struct DefaultInitStr
  {
    std::string s = "hello";
  };

  // fe04: Conversion operator on AU_LIFETIME class defaults to AU_IN(self) instead of class lifetime,
  // and C++ attribute grammar makes annotating `operator std::string_view()` awkward.
  class AU_LIFETIME(a) StrWrapper
  {
    std::string_view AU_IN(a) m_v;

public:
    explicit StrWrapper(std::string_view AU_IN(a) v) : m_v(v)
    {
    }
    operator std::string_view() const
    {
      return m_v;
    }
  };
} // namespace false_errors
