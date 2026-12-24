// Round 2: Skipped subexpressions, missing return, constant-init bypassing checks
#include <auxid/validator.hpp>
#include <compare>
#include <memory>
#include <span>
#include <string>
#include <string_view>
#include <vector>

AU_PROFILE(strict);

namespace r2_skipped_subexprs
{
  auto push_many(std::vector<int> &v) -> int
  {
    for (int i = 0; i < 100; ++i)
      v.push_back(i);
    return 1;
  }

  struct WithStatic
  {
    static constexpr int k = 7;
    enum E
    {
      Val = 1
    };
  };

  // k01: MemberExpr for static const ignores e->getBase() completely!
  auto k01_member_static_const_skip() -> int
  {
    std::vector<int> v{42};
    int &r = v[0];
    WithStatic s;
    int z = (push_many(v), s).k;
    return r + z;
  }

  // k02: MemberExpr for EnumConstantDecl ignores e->getBase() completely!
  auto k02_member_enum_const_skip() -> int
  {
    std::vector<int> v{42};
    int &r = v[0];
    WithStatic s;
    int z = (push_many(v), s).Val;
    return r + z;
  }

  // k03: MemberExpr for static const allows raw pointer deref and const_cast inside base!
  auto k03_member_static_const_banned(const int &x) -> int
  {
    WithStatic s;
    int z = (const_cast<int &>(x) = 99, s).k;
    return z;
  }

  // k04: CK_NullToPointer ignores subexpression (push_many(v), nullptr)!
  auto k04_null_to_ptr_comma_skip() -> int
  {
    std::vector<int> v{42};
    int &r = v[0];
    const int *p = (push_many(v), nullptr);
    return p == nullptr ? r : 0;
  }

  // k05: strong_ordering operator==(strong_ordering, strong_ordering) skips 2nd operand!
  auto k05_ordering_rhs_skip() -> int
  {
    std::vector<int> v{42};
    int &r = v[0];
    bool b = ((1 <=> 2) == (push_many(v), 1 <=> 2));
    return b ? 0 : r;
  }

  // k06: missing return statement in reference-returning function
  auto k06_missing_return_ref(const int &x) -> const int &
  {
    (void)x;
  }

  // k07: missing return statement in unique_ptr-returning function
  auto k07_missing_return_uptr() -> std::unique_ptr<int>
  {
  }

  // k08: missing return statement in string-returning function
  auto k08_missing_return_str() -> std::string
  {
  }

  // k09: static constexpr string_view with OOB length bypasses forbid_strings
  auto k09_static_const_sv_oob() -> char
  {
    static constexpr std::string_view g("hi", 10000);
    return g[5000];
  }


  // k10: static constexpr string_view(nullptr, 100) bypasses forbid_strings
  auto k10_static_const_sv_null() -> char
  {
    static constexpr std::string_view g(nullptr, 100);
    return g[0];
  }

  // k11: static constexpr span("hi", 10000) bypasses forbid_strings
  auto k11_static_const_span_oob() -> char
  {
    static constexpr std::span<const char> sp("hi", 10000);
    return sp[5000];
  }

  // k12: default member initializer constant-expr string_view("hi", 10000) bypasses forbid_strings
  struct BadDefaultInit
  {
    std::string_view AU_IN(static) v = std::string_view("hi", 10000);
  };

  auto k12_default_member_init_sv_oob() -> char
  {
    BadDefaultInit b;
    return b.v[5000];
  }

  // k13: global const string_view("hi", 10000)
  const std::string_view g_bad_sv("hi", 10000);

  auto k13_global_const_sv_oob() -> char
  {
    return g_bad_sv[5000];
  }
} // namespace r2_skipped_subexprs
