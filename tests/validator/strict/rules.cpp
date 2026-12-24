// What a Strict file may not contain, or may not contain yet.
#include <auxid/validator.hpp>

#include "legacy.hpp"
#include "trusted.hpp"

#include <algorithm>
#include <deque>
#include <memory>
#include <span>
#include <string>
#include <string_view>
#include <vector>

AU_PROFILE(strict);

namespace rules
{
  int g_counter = 0;

  auto globals() -> int
  {
    return g_counter; // expect: mutable-global
  }

  auto legacy() -> int
  {
    return legacy_call(); // expect: unchecked-call
  }

  auto legacy_trusted() -> int
  {
    int n = 0;
    AU_TRUSTED("legacy_call has no side effects")
    {
      n = legacy_call();
    }
    return n;
  }

  auto trusted(const int &x) -> const int &
  {
    return trusted_call(x);
  }

  auto deref(const int *p) -> int
  {
    return *p; // expect: raw-pointer
  }

  auto arithmetic(const int *p) -> bool
  {
    return p + 1 == nullptr; // expect: raw-pointer
  }

  auto mutable_pointer(int *p) -> bool // Holding one is fine. Following it is not.
  {
    return p == nullptr;
  }

  auto casts(const int &x) -> void
  {
    const_cast<int &>(x) = 1; // expect: banned
  }

  auto c_cast(const int &x) -> void
  {
    ((int &) x) = 1; // expect: banned
  }

  auto trusted_jump() -> void
  {
    while (true)
    {
      AU_TRUSTED("test") // expect: unsupported
      {
        break;
      }
    }
  }

  auto trusted_with_its_own_loop() -> void
  {
    AU_TRUSTED("test")
    {
      while (true)
      {
        break;
      }
    }
  }

  auto range_over_array() -> int
  {
    int sum = 0;
    for (const int x : {1, 2, 3}) // expect: unsupported
      sum += x;
    return sum;
  }

  auto lambdas() -> void
  {
    const auto f = [] {};
    f();
  }

  auto unknown() -> void
  {
    const std::deque<int> m; // expect: unknown-library
  }

  auto unknown_function(int x, int low, int high) -> int
  {
    return std::clamp(x, low, high); // expect: unknown-library
  }

  auto uninitialized() -> void
  {
    int x; // expect: uninitialized
  }

  auto no_reason() -> void
  {
    AU_TRUSTED("") // expect: trusted-reason
    {
    }
  }

  struct NoLifetime
  {
    std::string_view text; // expect: missing-lifetime
  };

  struct Mutable
  {
    mutable int n = 0; // expect: banned
  };

  struct AU_LIFETIME(a) HoldsMutable
  {
    std::string_view &AU_IN(a) n; // expect: unsupported
  };

  struct Base
  {
    int n = 0;
  };

  struct Derived : virtual Base // expect: unsupported
  {
  };

  struct Virtual
  {
    virtual auto f() -> void
    {
    }
  };

  auto shared_to_mutable(const std::vector<int> &v) -> int &; // Never defined, so never checked.

  auto from_either(int &x, int &y) -> int &; // Ambiguous, and an error where it is called.

  auto call_ambiguous() -> void
  {
    int a = 1;
    int b = 2;
    from_either(a, b); // expect: missing-lifetime
  }

  auto spec_late(int x) -> int
  {
    const int y = x;
    AU_REQUIRES(x > 0); // expect: spec
    return y;
  }

  auto spec_changes(int x) -> int
  {
    AU_REQUIRES((x = 1) > 0); // expect: spec
    return x;
  }

  auto assert_anywhere(std::vector<int> &v) -> int
  {
    AU_ASSERT(!v.empty());
    for (int i = 0; i < 2; ++i)
      AU_ASSERT(i < 2);
    const int &first = v[0];
    AU_ASSERT(v.size() > 1 && first > 0);
    return first;
  }

  auto assert_changes(int x) -> int
  {
    const int y = x;
    AU_ASSERT((x = 1) > 0); // expect: spec
    return y;
  }

  auto assert_borrows(std::vector<int> &v) -> int
  {
    const int &first = v[0];
    v.clear();
    AU_ASSERT(first > 0); // expect: invalidated-borrow
    return 1;
  }

  auto assert_teaches_nothing(const std::unique_ptr<int> &p) -> int
  {
    AU_ASSERT(p != nullptr);
    return *p; // expect: maybe-empty
  }

  auto assert_inside(int x) -> int
  {
    return AU_ASSERT(x > 0), x; // expect: spec
  }

  template<typename T> auto never_used(T x) -> T // expect: not-instantiated
  {
    return x;
  }

  auto mutable_span(std::span<int> s) -> size_t
  {
    return s.size();
  }

  enum class Kind
  {
    A,
    B,
  };

  auto with_default(Kind k) -> int
  {
    switch (k)
    {
    case Kind::A:
      return 1;
    default: // expect: switch-default
      return 2;
    }
  }

  auto declared(const int &AU_IN(a) x, const int &AU_IN(b) y) -> const int &AU_IN(a);

  auto declared(const int &AU_IN(b) x, const int &AU_IN(a) y) -> const int &AU_IN(b) // expect: annotation-mismatch
  {
    return x;
  }

  auto reinterpret(const long &x) -> const int &
  {
    return reinterpret_cast<const int &>(x); // expect: banned
  }

  auto allocate() -> void
  {
    delete new int(1); // expect: raw-pointer
  }
} // namespace rules
