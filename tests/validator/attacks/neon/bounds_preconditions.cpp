// Unchecked bounds/precondition accesses accepted with 0 errors in Strict mode.
// The validator design assumes these panic/trap at run time, which requires a hardened
// standard library build (e.g. _LIBCPP_HARDENING_MODE_DEBUG / _EXTENSIVE) and does not
// hold for ordinary unhardened builds (where each is UB).
#include <auxid/validator.hpp>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

AU_PROFILE(strict);

namespace bounds_preconditions
{
  auto bp01_vec_subscript_oob() -> int
  {
    std::vector<int> v;
    return v[0];
  }

  auto bp02_vec_front_empty() -> int
  {
    std::vector<int> v;
    return v.front();
  }

  auto bp03_vec_back_empty() -> int
  {
    std::vector<int> v;
    return v.back();
  }

  auto bp04_vec_pop_back_empty() -> void
  {
    std::vector<int> v;
    v.pop_back();
  }

  auto bp05_str_subscript_oob() -> char
  {
    std::string s = "hi";
    return s[100];
  }

  auto bp06_str_pop_back_empty() -> void
  {
    std::string s;
    s.pop_back();
  }

  auto bp07_sv_subscript_oob() -> char
  {
    std::string_view sv = "";
    return sv[0];
  }

  auto bp08_sv_front_empty() -> char
  {
    std::string_view sv;
    return sv.front();
  }

  auto bp09_sv_remove_prefix_oob() -> void
  {
    std::string_view sv = "hi";
    sv.remove_prefix(100);
  }

  auto bp10_sv_remove_suffix_oob() -> void
  {
    std::string_view sv = "hi";
    sv.remove_suffix(100);
  }

  auto bp11_span_subscript_oob() -> int
  {
    std::span<const int> sp;
    return sp[0];
  }

  auto bp12_span_subspan_oob() -> size_t
  {
    std::vector<int> v{1, 2};
    std::span<const int> sp(v);
    return sp.subspan(100).size();
  }

  auto bp13_span_first_oob() -> size_t
  {
    std::vector<int> v{1, 2};
    std::span<const int> sp(v);
    return sp.first(100).size();
  }

  auto bp14_optional_deref_empty() -> int
  {
    std::optional<int> o;
    return *o;
  }

  auto bp15_optional_arrow_empty() -> size_t
  {
    std::optional<std::string> o;
    return o->size();
  }

  auto bp16_unique_ptr_deref_null() -> int
  {
    std::unique_ptr<int> p;
    return *p;
  }

  auto bp17_unique_ptr_arrow_null() -> size_t
  {
    std::unique_ptr<std::string> p;
    return p->size();
  }
} // namespace bounds_preconditions
