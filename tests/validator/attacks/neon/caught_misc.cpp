// Caught regression tests: Templates, statics, globals, arrays, unions, pointers, recursion, bounds, misc
#include <auxid/validator.hpp>
#include <array>
#include <initializer_list>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

AU_PROFILE(strict);

namespace r1_misc
{
  // g01: template class instantiated with mutable ref (bypasses HoldsMutable?)
  template<typename T> struct Wrap
  {
    T x;
  };

  auto g01_template_mut_ref() -> int
  {
    std::vector<int> v{42};
    Wrap<int &> w{v[0]};
    for (int i = 0; i < 100; ++i)
      v.push_back(i);
    return w.x;
  }

  // g02: template class instantiated with mutable span
  auto g02_template_mut_span() -> int
  {
    std::vector<int> v{42};
    Wrap<std::span<int>> w{v};
    for (int i = 0; i < 100; ++i)
      v.push_back(i);
    return w.x[0];
  }

  // g03: template explicit specialization hiding a borrow without AU_LIFETIME
  template<typename T> struct Hide
  {
    int n = 0;
  };

  template<> struct Hide<int>
  {
    std::string_view v = "static";
  };

  auto g03_template_spec_borrow() -> char
  {
    Hide<int> h;
    {
      std::string s = "temporary long string allocated on heap 1234567890";
      h.v = s;
    }
    return h.v[0];
  }

  // g04: static local variable (mutable!) storing dangling view across calls
  auto g04_static_local_dangling(bool first) -> char
  {
    static std::string_view saved = "static";
    if (first)
    {
      std::string local = "temporary long string allocated on heap 1234567890";
      saved = local;
      return 'a';
    }
    return saved[0];
  }

  // g05: static inline class member (mutable!)
  struct StaticMem
  {
    static inline std::string_view saved = "static";
  };

  auto g05_static_member_dangling(bool first) -> char
  {
    if (first)
    {
      std::string local = "temporary long string allocated on heap 1234567890";
      StaticMem::saved = local;
      return 'a';
    }
    return StaticMem::saved[0];
  }

  // g06: thread_local variable storing dangling view
  auto g06_thread_local_dangling(bool first) -> char
  {
    thread_local std::string_view saved = "static";
    if (first)
    {
      std::string local = "temporary long string allocated on heap 1234567890";
      saved = local;
      return 'a';
    }
    return saved[0];
  }

  // g07: C array out-of-bounds constant index
  auto g07_c_array_oob_pos() -> int
  {
    int a[3] = {1, 2, 3};
    return a[3];
  }

  auto g07b_c_array_oob_neg() -> int
  {
    int a[3] = {1, 2, 3};
    return a[-1];
  }

  // g08: C array uninitialized
  auto g08_c_array_uninit() -> int
  {
    int a[3];
    return a[0];
  }

  // g09: C array decay to pointer returned
  auto g09_c_array_decay_return() -> const int *
  {
    int a[3] = {1, 2, 3};
    return a;
  }

  // g10: reference to pointer storing address of local
  auto g10_store_ptr(const int *&out, const int &x) -> void
  {
    out = &x;
  }

  auto g10_call() -> const int *
  {
    const int *p = nullptr;
    {
      int local = 42;
      g10_store_ptr(p, local);
    }
    return p;
  }

  // g11: union type confusion / reading inactive member
  union BadUnion
  {
    int i;
    std::string_view v;
  };

  auto g11_union_inactive() -> int
  {
    union U
    {
      int i;
      double d;
    };
    U u{};
    u.i = 12345;
    return static_cast<int>(u.d);
  }

  // g12: decltype(auto) returning ref to local via parentheses
  auto g12_decltype_auto_local(int x) -> decltype(auto)
  {
    return (x);
  }

  auto g12_call() -> int
  {
    const int &r = g12_decltype_auto_local(42);
    return r;
  }



  // g14: recursion mutating vector while caller holds ref
  auto g14_rec(std::vector<int> &v, int depth) -> int
  {
    if (depth == 0)
    {
      for (int i = 0; i < 100; ++i)
        v.push_back(i);
      return 0;
    }
    int &r = v[0];
    int sub = g14_rec(v, depth - 1);
    return r + sub;
  }

  // g15: constexpr function returning dangling ref
  constexpr auto g15_constexpr_dangling() -> const int &
  {
    int x = 1;
    return x;
  }

  // g16: if constexpr branch containing UB
  template<bool B> auto g16_if_constexpr() -> char
  {
    if constexpr (B)
    {
      std::string_view v = std::string("temporary long string allocated on heap 1234567890");
      return v[0];
    }
    else
    {
      return 'a';
    }
  }

  auto g16_call() -> char
  {
    return g16_if_constexpr<true>();
  }






  // g22: std::array uninit / oob
  auto g22_std_array() -> int
  {
    std::array<int, 3> a;
    return a[0];
  }

  // g23: C array of string_view holding dangling local
  auto g23_c_array_of_sv() -> char
  {
    std::string_view arr[2] = {"a", "b"};
    {
      std::string s = "temporary long string allocated on heap 1234567890";
      arr[0] = s;
    }
    return arr[0][0];
  }

  // g24: const global holding pointer/view? No, static const local initialized with param!
  auto g24_static_const_local(const std::string &s) -> char
  {
    static const std::string_view saved = s;
    return saved[0];
  }

  auto g24_call() -> char
  {
    {
      std::string s1 = "temporary long string allocated on heap 1234567890";
      (void)g24_static_const_local(s1);
    }
    std::string s2 = "second string";
    return g24_static_const_local(s2);
  }
} // namespace r1_misc
