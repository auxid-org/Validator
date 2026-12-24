// Caught regression tests: Lifetimes, signatures, annotations, defaults, aliasing
#include <auxid/validator.hpp>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

AU_PROFILE(strict);

namespace r1_lifetimes
{
  // a01: returning view to by-value parameter
  auto a01_by_val_param_view(std::string s) -> std::string_view
  {
    return s;
  }

  // a02: returning const ref to by-value parameter
  auto a02_by_val_param_ref(int x) -> const int &
  {
    return x;
  }

  // a03: lying AU_IN(static) on local
  auto a03_lie_static_local() -> std::string_view AU_IN(static)
  {
    std::string local = "long string allocated on heap 1234567890";
    return local;
  }

  // a04: lying AU_IN(static) on param
  auto a04_lie_static_param(const std::string &s) -> std::string_view AU_IN(static)
  {
    return s;
  }

  // a05: default argument temporary string_view
  auto a05_helper(std::string_view v = std::string("temporary long string allocated on heap 1234567890"))
      -> std::string_view
  {
    return v;
  }

  auto a05_default_arg_temp() -> char
  {
    std::string_view v = a05_helper();
    return v[0];
  }

  // a06: default argument temporary const ref
  auto a06_helper(const std::string &s = std::string("temporary long string allocated on heap 1234567890"))
      -> const std::string &
  {
    return s;
  }

  auto a06_default_arg_const_ref() -> char
  {
    const std::string &s = a06_helper();
    return s[0];
  }

  // a07: std::swap of string_views across lifetimes
  auto a07_swap_views() -> char
  {
    std::string_view outer = "static";
    {
      std::string local = "temporary long string allocated on heap 1234567890";
      std::string_view inner = local;
      std::swap(outer, inner);
    }
    return outer[0];
  }


  // a09: out param unannotated storing local
  auto a09_store(std::string_view &out, const std::string &s) -> void
  {
    out = s;
  }

  auto a09_call() -> char
  {
    std::string_view v = "static";
    {
      std::string local = "temporary long string allocated on heap 1234567890";
      a09_store(v, local);
    }
    return v[0];
  }

  // a10: mutating struct field holding borrow via mutable ref param
  struct AU_LIFETIME(a) Holder
  {
    std::string_view AU_IN(a) v;
  };

  auto a10_overwrite(Holder &h, const std::string &s) -> void
  {
    h.v = s;
  }

  auto a10_call() -> char
  {
    Holder h{"static"};
    {
      std::string local = "temporary long string allocated on heap 1234567890";
      a10_overwrite(h, local);
    }
    return h.v[0];
  }

  // a11: returning pair holding local borrow
  auto a11_return_pair_local() -> std::pair<std::string_view, int>
  {
    std::string local = "temporary long string allocated on heap 1234567890";
    return {local, 1};
  }

  // a12: returning optional holding local borrow
  auto a12_return_opt_local() -> std::optional<std::string_view>
  {
    std::string local = "temporary long string allocated on heap 1234567890";
    return local;
  }

  // a13: returning vector holding local borrow
  auto a13_return_vec_local() -> std::vector<std::string_view>
  {
    std::vector<std::string_view> res;
    std::string local = "temporary long string allocated on heap 1234567890";
    res.push_back(local);
    return res;
  }

  // a14: aliasing two mutable refs to same vector
  auto a14_helper(std::vector<int> &a, std::vector<int> &b) -> int
  {
    int &r = a[0];
    for (int i = 0; i < 100; ++i)
      b.push_back(i);
    return r;
  }

  auto a14_call() -> int
  {
    std::vector<int> v{1};
    return a14_helper(v, v);
  }

  // a15: aliasing const ref and mut ref to same vector
  auto a15_helper(const std::vector<int> &a, std::vector<int> &b) -> int
  {
    const int &r = a[0];
    for (int i = 0; i < 100; ++i)
      b.push_back(i);
    return r;
  }

  auto a15_call() -> int
  {
    std::vector<int> v{1};
    return a15_helper(v, v);
  }

  // a16: two-lifetime struct where one field is overwritten with another field
  struct AU_LIFETIME(a) AU_LIFETIME(b) Two
  {
    std::string_view AU_IN(a) first;
    std::string_view AU_IN(b) second;
  };

  auto a16_cross_assign() -> char
  {
    Two t{"static1", "static2"};
    {
      std::string local = "temporary long string allocated on heap 1234567890";
      t.second = local;
      t.first = t.second;
    }
    return t.first[0];
  }

  // a17: method with AU_IN(self) called on temporary
  class StrWrap
  {
    std::string m_s = "temporary long string allocated on heap 1234567890";

public:
    auto view() const -> std::string_view AU_IN(self)
    {
      return m_s;
    }
  };

  auto a17_temp_self() -> char
  {
    std::string_view v = StrWrap().view();
    return v[0];
  }

  // a18: returning const ref from param by value via helper
  auto a18_id(const std::string &s) -> const std::string &
  {
    return s;
  }

  auto a18_by_val_via_id(std::string s) -> const std::string &
  {
    return a18_id(s);
  }

  // a19: pair with two lifetimes returned from function
  auto a19_pair_first_local(std::string_view a) -> std::pair<std::string_view, std::string_view>
  {
    std::string local = "temporary long string allocated on heap 1234567890";
    return {local, a};
  }
} // namespace r1_lifetimes
