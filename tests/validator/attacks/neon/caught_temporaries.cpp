// Caught regression tests: Temporaries, lifetime extension, materialization
#include <auxid/validator.hpp>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

AU_PROFILE(strict);

namespace r1_temporaries
{
  template<typename T> class TBox
  {
    T m_val;

public:
    explicit TBox(T v) : m_val(std::move(v))
    {
    }
    auto ref() const -> const T &
    {
      return m_val;
    }
  };

  auto make_str() -> std::string
  {
    return "temporary long string allocated on heap 1234567890";
  }

  auto make_vec() -> std::vector<int>
  {
    return {10, 20, 30};
  }

  auto make_pair_str() -> std::pair<std::string, int>
  {
    return {"temporary long string allocated on heap 1234567890", 1};
  }

  auto make_opt_str() -> std::optional<std::string>
  {
    return std::string("temporary long string allocated on heap 1234567890");
  }

  auto id_str(const std::string &s) -> const std::string &
  {
    return s;
  }

  // b01: string_view from temporary string
  auto b01_sv_from_temp_str() -> char
  {
    std::string_view v = make_str();
    return v[0];
  }

  // b02: const char& from temporary string subscript
  auto b02_ref_to_temp_subscript() -> char
  {
    const char &c = make_str()[0];
    return c;
  }

  // b03: const int& from temporary vector subscript
  auto b03_ref_to_temp_vec_elem() -> int
  {
    const int &r = make_vec()[0];
    return r;
  }

  // b04: const ref from temporary Box::ref()
  auto b04_ref_to_temp_box_method() -> char
  {
    const std::string &r = TBox<std::string>(make_str()).ref();
    return r[0];
  }

  // b05: const ref from identity(temporary)
  auto b05_ref_to_temp_identity() -> char
  {
    const std::string &r = id_str(make_str());
    return r[0];
  }

  // b06: ternary returning ref to temporary element
  auto b06_ref_to_temp_ternary(bool cond, const int &x) -> int
  {
    const int &r = cond ? make_vec()[0] : x;
    return r;
  }


  // b08: range-based for over temporary method return ref
  auto b08_range_for_temp_box_ref() -> int
  {
    int sum = 0;
    for (int x : TBox<std::vector<int>>(make_vec()).ref())
      sum += x;
    return sum;
  }

  // b09: chained string::substr temporary -> string_view
  auto b09_chained_temp_substr(const std::string &s) -> char
  {
    std::string_view v = s.substr(0, 5);
    return v[0];
  }

  // b10: deref temporary optional
  auto b10_temp_opt_deref() -> char
  {
    const std::string &s = *make_opt_str();
    return s[0];
  }

  // b11: deref temporary unique_ptr
  auto b11_temp_unique_deref() -> int
  {
    const int &r = *std::make_unique<int>(99);
    return r;
  }

  // b12: aggregate with const ref bound to temporary
  struct AU_LIFETIME(a) RefAgg
  {
    const std::string &AU_IN(a) r;
  };


  // b13: span from temporary vector
  auto b13_span_from_temp_vec() -> int
  {
    std::span<const int> sp = make_vec();
    return sp[0];
  }

  // b14: returning lifetime-extended local temporary
  auto b14_return_ext_temp() -> const std::string &
  {
    const std::string &s = make_str();
    return s;
  }

  // b15: string_view in pair from temporary
  auto b15_temp_in_pair() -> char
  {
    std::pair<std::string_view, int> p{make_str(), 1};
    return p.first[0];
  }

  // b16: string_view in optional from temporary
  auto b16_temp_in_opt() -> char
  {
    std::optional<std::string_view> o{make_str()};
    return (*o)[0];
  }

  // b17: string_view from string::operator+
  auto b17_sv_from_concat(const std::string &a, const std::string &b) -> char
  {
    std::string_view v = a + b;
    return v[0];
  }

  // b18: range-based for over temporary string_view of temporary string
  auto b18_range_for_sv_temp() -> char
  {
    char res = 0;
    for (char c : std::string_view(make_str()))
      res = c;
    return res;
  }

  // b19: ctor initializing const ref member from temporary via identity function
  class AU_LIFETIME(a) CtorTempRef
  {
    const std::string &AU_IN(a) m_r;

public:
    CtorTempRef() : m_r(id_str(make_str()))
    {
    }
    auto first() const -> char
    {
      return m_r[0];
    }
  };

  auto b19_ctor_temp_ref() -> char
  {
    CtorTempRef c;
    return c.first();
  }

  // b20: C++20 parenthesized aggregate init (does not extend temporary lifetime)
  auto b20_paren_agg_temp_ref() -> char
  {
    RefAgg a(make_str());
    return a.r[0];
  }
} // namespace r1_temporaries
