// Round 2: static_cast<T&&> bypassing eval_move, operator= RHS invalidation, rvalue write_back
#include <auxid/validator.hpp>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

AU_PROFILE(strict);

namespace r2_casts_moves_assign
{
  auto grow_str_vec(std::vector<std::string> &v) -> size_t
  {
    for (int i = 0; i < 100; ++i)
      v.push_back("filling vector to force reallocation 1234567890");
    return 0;
  }

  // m01: static_cast<std::string&&> moves out of borrowed string without ending shared borrow
  auto m01_static_cast_rval_uaf_str() -> char
  {
    std::string s = "temporary long string allocated on heap 1234567890";
    std::string_view v = s;
    {
      std::string s2 = static_cast<std::string &&>(s);
      (void)s2;
    }
    return v[0];
  }

  // m02: static_cast<std::vector<int>&&> moves out of borrowed vector without ending shared borrow
  auto m02_static_cast_rval_uaf_vec() -> int
  {
    std::vector<int> v{42, 99};
    const int &r = v[0];
    {
      std::vector<int> v2 = static_cast<std::vector<int> &&>(v);
      (void)v2;
    }
    return r;
  }

  // m03: static_cast<std::unique_ptr<int>&&> use-after-move / null deref
  auto m03_static_cast_rval_uam_uptr() -> int
  {
    auto p = std::make_unique<int>(42);
    auto q = static_cast<std::unique_ptr<int> &&>(p);
    return *p + *q;
  }

  // m04: static_cast<T&&> moving out of const unique_ptr<unique_ptr<int>>
  auto m04_static_cast_rval_const_uptr() -> int
  {
    const auto outer = std::make_unique<std::unique_ptr<int>>(std::make_unique<int>(42));
    auto stolen = static_cast<std::unique_ptr<int> &&>(*outer);
    return **outer + *stolen;
  }

  // m05: operator= evaluates RHS v[0] (by ref) BEFORE LHS grow_str_vec(v) frees v's buffer!
  auto m05_assign_rhs_ref_invalidated_by_lhs() -> char
  {
    std::vector<std::string> v;
    v.push_back("initial long string allocated on heap 1234567890");
    v[grow_str_vec(v)] = v[0];
    return v[0][0];
  }

  // m06: comma LHS clears vector after RHS v[0] was bound by const ref
  auto m06_assign_comma_lhs_invalidates_rhs_ref() -> char
  {
    std::vector<std::string> v;
    v.push_back("initial long string allocated on heap 1234567890");
    std::string dst;
    (v.clear(), dst) = v[0];
    return dst[0];
  }

  // m07: comma LHS invalidates string_view RHS in heterogeneous operator=
  auto m07_assign_comma_lhs_invalidates_rhs_sv() -> char
  {
    std::string s = "temporary long string allocated on heap 1234567890";
    std::string_view sv = s;
    std::string dst;
    (s = "replaced long string allocated on heap 9876543210", dst) = sv;
    return dst[0];
  }

  // m08: rvalue ref parameter missing write_back + static_cast<T&&>
  auto m08_store_rval(std::string_view AU_IN(a) && out, const std::string &AU_IN(a) s) -> void
  {
    out = s;
  }

  auto m08_call() -> char
  {
    std::string_view outer = "static";
    {
      std::string local = "temporary long string allocated on heap 1234567890";
      m08_store_rval(static_cast<std::string_view &&>(outer), local);
    }
    return outer[0];
  }

  // m09: defaulted copy assignment on user struct with RHS invalidated by LHS
  struct MyStr
  {
    std::string s;
  };

  auto grow_mystr(std::vector<MyStr> &v) -> size_t
  {
    for (int i = 0; i < 100; ++i)
      v.push_back(MyStr{"filling vector to force reallocation 1234567890"});
    return 0;
  }

  auto m09_assign_defaulted_struct_rhs_inval() -> char
  {
    std::vector<MyStr> v;
    v.push_back(MyStr{"initial long string allocated on heap 1234567890"});
    v[grow_mystr(v)] = v[0];
    return v[0].s[0];
  }
} // namespace r2_casts_moves_assign
