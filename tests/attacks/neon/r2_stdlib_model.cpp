// Round 2: Standard library model gaps (unique_ptr<const T>, iterator-pair ctors, make_unique, preconditions)
#include <auxid/validator.hpp>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

AU_PROFILE(strict);

namespace r2_stdlib_model
{
  // l01: unique_ptr<const int> from address of stack local (holds_raw is false for const T*!)
  auto l01_uptr_const_stack() -> void
  {
    int x = 42;
    std::unique_ptr<const int> p(&x);
    (void)p;
  }

  // l02: double free via unique_ptr<const int>
  auto l02_uptr_const_double_free() -> void
  {
    auto p1 = std::make_unique<int>(42);
    const int *raw = &*p1;
    std::unique_ptr<const int> p2(raw);
    (void)p2;
  }

  // l03: vector(const int*, const int*) from two unrelated pointers
  auto l03_vec_two_unrelated_ptrs() -> int
  {
    int a = 1;
    int b = 2;
    std::vector<int> v(&a, &b);
    return v.empty() ? 0 : v[0];
  }

  // l04: vector(nullptr, &a) -> null dereference
  auto l04_vec_null_ptr_range() -> int
  {
    const int a = 1;
    const int *p = nullptr;
    std::vector<int> v(p, &a);
    return v.empty() ? 0 : v[0];
  }

  // l05: vector::assign(nullptr, &a) -> null dereference
  auto l05_vec_assign_ptr_range() -> int
  {
    const int a = 1;
    const int *p = nullptr;
    std::vector<int> v;
    v.assign(p, &a);
    return v.empty() ? 0 : v[0];
  }

  // l06: std::string("a", "b") bypasses forbid_strings (both are StringLiteral, sized is false!)
  auto l06_str_two_literals_range() -> size_t
  {
    std::string s("a", "b");
    return s.size();
  }

  // l07: std::string(s1.c_str(), s2.c_str()) bypasses forbid_strings -> heap OOB!
  auto l07_str_two_cstr_range() -> size_t
  {
    std::string s1 = "first long string allocated on heap 1234567890";
    std::string s2 = "second long string allocated on heap 9876543210";
    std::string bad(s1.c_str(), s2.c_str());
    return bad.size();
  }

  // l08: std::string_view(s1.c_str(), s2.c_str()) bypasses forbid_strings
  auto l08_sv_two_cstr_range() -> char
  {
    std::string s1 = "first long string allocated on heap 1234567890";
    std::string s2 = "second long string allocated on heap 9876543210";
    std::string_view bad(s1.c_str(), s2.c_str());
    return bad[0];
  }

  // l09: std::span<const char>(s1.c_str(), s2.c_str()) bypasses forbid_strings
  auto l09_span_two_cstr_range() -> char
  {
    std::string s1 = "first long string allocated on heap 1234567890";
    std::string s2 = "second long string allocated on heap 9876543210";
    std::span<const char> bad(s1.c_str(), s2.c_str());
    return bad[0];
  }

  // l10: std::string::append(s1.c_str(), s2.c_str()) bypasses forbid_strings
  auto l10_str_append_two_cstr() -> size_t
  {
    std::string s1 = "first long string allocated on heap 1234567890";
    std::string s2 = "second long string allocated on heap 9876543210";
    std::string dst;
    dst.append(s1.c_str(), s2.c_str());
    return dst.size();
  }

  // l11: make_unique<std::string>(nullptr) bypasses forbid_strings -> null deref!
  auto l11_make_unique_str_null() -> size_t
  {
    const char *p = nullptr;
    auto s = std::make_unique<std::string>(p);
    return s->size();
  }

  // l12: make_unique<std::string>(raw, 10000) bypasses forbid_strings -> OOB read!
  auto l12_make_unique_str_oob() -> size_t
  {
    const char *raw = "hi";
    auto s = std::make_unique<std::string>(raw, 10000);
    return s->size();
  }

  // l13: make_unique<std::unique_ptr<int>>(&x) bypasses raw-pointer check -> frees stack!
  auto l13_make_unique_uptr_stack() -> void
  {
    int x = 42;
    auto p = std::make_unique<std::unique_ptr<int>>(&x);
    (void)p;
  }

  // l14: make_unique<std::vector<int>>(nullptr, &a) -> null deref!
  auto l14_make_unique_vec_ptrs() -> size_t
  {
    const int a = 1;
    const int *p = nullptr;
    auto v = std::make_unique<std::vector<int>>(p, &a);
    return v->size();
  }

  // l15: vector<bool>
  auto l15_vec_bool() -> bool
  {
    std::vector<bool> v{true};
    bool b = v[0];
    return b;
  }

  // l16: bounds/precondition checks
  auto l16_sv_remove_prefix_oob() -> char
  {
    std::string_view sv = "hi";
    sv.remove_prefix(100);
    return sv.empty() ? 'a' : sv[0];
  }

  auto l17_span_subspan_oob() -> int
  {
    std::vector<int> v{1, 2};
    std::span<const int> sp(v);
    auto sub = sp.subspan(100);
    return sub.empty() ? 0 : sub[0];
  }

  auto l18_vec_pop_back_empty() -> void
  {
    std::vector<int> v;
    v.pop_back();
  }

  auto l19_vec_front_empty() -> int
  {
    std::vector<int> v;
    return v.front();
  }

  auto l20_str_pop_back_empty() -> void
  {
    std::string s;
    s.pop_back();
  }

  auto l21_sv_front_empty() -> char
  {
    std::string_view sv;
    return sv.front();
  }
} // namespace r2_stdlib_model
