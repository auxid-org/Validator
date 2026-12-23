// Caught regression tests: Lambdas
#include <auxid/validator.hpp>
#include <memory>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

AU_PROFILE(strict);

namespace r1_lambdas
{
  template<typename F> class LBox
  {
    F m_f;

public:
    explicit LBox(F f) : m_f(std::move(f))
    {
    }
    auto call() const -> char
    {
      return m_f();
    }
  };

  auto push_one(std::vector<int> &v) -> void
  {
    for (int i = 0; i < 100; ++i)
      v.push_back(i);
  }

  // c01: return ref-capturing lambda
  auto c01_return_ref_lambda()
  {
    std::string local = "temporary long string allocated on heap 1234567890";
    return [&]() -> char { return local[0]; };
  }

  auto c01_call() -> char
  {
    auto f = c01_return_ref_lambda();
    return f();
  }

  // c02: init-capture string_view of local, returned
  auto c02_init_capture_sv()
  {
    std::string local = "temporary long string allocated on heap 1234567890";
    return [v = std::string_view(local)]() -> char { return v[0]; };
  }

  auto c02_call() -> char
  {
    auto f = c02_init_capture_sv();
    return f();
  }

  // c03: init-capture pointer to local, returned
  auto c03_init_capture_ptr()
  {
    int local = 42;
    return [p = &local]() -> const int * { return p; };
  }

  auto c03_call() -> const int *
  {
    auto f = c03_init_capture_ptr();
    return f();
  }

  // c04: capture this dangling
  class SelfLam
  {
    std::string m_s = "temporary long string allocated on heap 1234567890";

public:
    auto make_lam() const
    {
      return [this]() -> char { return m_s[0]; };
    }
  };

  auto c04_capture_this_dangling() -> char
  {
    auto f = SelfLam().make_lam();
    return f();
  }

  // c05: copy mutating lambda that mutates via helper
  auto c05_copy_mut_via_helper() -> int
  {
    std::vector<int> v{1};
    auto f = [&v]() -> void { push_one(v); };
    auto g = f;
    f();
    g();
    return v[0];
  }

  // c06: copy mutating lambda via nested lambda
  auto c06_copy_mut_nested() -> int
  {
    std::vector<int> v{1};
    auto f = [&v]() -> void {
      auto inner = [&v]() -> void { v.push_back(2); };
      inner();
    };
    auto g = f;
    f();
    g();
    return v[0];
  }

  // c07: lambda mutates vector while ref to element is live
  auto c07_lam_mut_while_borrowed() -> int
  {
    std::vector<int> v{1};
    int &r = v[0];
    auto f = [&v]() -> void { push_one(v); };
    f();
    return r;
  }

  // c08: lambda captures ref to element, vector mutated, lambda called
  auto c08_lam_cap_elem_invalidated() -> int
  {
    std::vector<int> v{1};
    int &r = v[0];
    auto f = [&r]() -> int { return r; };
    push_one(v);
    return f();
  }

  // c09: generic lambda returning ref to temporary
  auto c09_generic_lambda_temp() -> char
  {
    auto id = [](const auto &x) -> const auto & { return x; };
    const std::string &r = id(std::string("temporary long string allocated on heap 1234567890"));
    return r[0];
  }

  // c10: generic lambda creating ref-capturing lambda
  auto c10_generic_lambda_cap() -> char
  {
    auto make = [](const auto &x) { return [&]() -> char { return x[0]; }; };
    auto f = make(std::string("temporary long string allocated on heap 1234567890"));
    return f();
  }

  // c11: nested lambda [=] inside [&] capturing ref
  auto c11_nested_val_inside_ref()
  {
    std::string local = "temporary long string allocated on heap 1234567890";
    std::string_view v = local;
    auto outer = [&v]() { return [=]() -> char { return v[0]; }; };
    return outer();
  }

  auto c11_call() -> char
  {
    auto f = c11_nested_val_inside_ref();
    return f();
  }

  // c12: lambda wrapped in template box and returned
  auto c12_lambda_in_box()
  {
    std::string local = "temporary long string allocated on heap 1234567890";
    auto f = [&]() -> char { return local[0]; };
    return LBox(f);
  }

  auto c12_call() -> char
  {
    auto b = c12_lambda_in_box();
    return b.call();
  }

  // c13: IIFE returning dangling ref
  auto c13_iife_dangling_ref() -> int
  {
    const int &r = []() -> const int & {
      int x = 5;
      return x;
    }();
    return r;
  }

  // c14: lambda with decltype(auto) returning ref to local
  auto c14_decltype_auto_lam() -> int
  {
    auto f = [](int x) -> decltype(auto) { return (x); };
    const int &r = f(42);
    return r;
  }

  // c15: mutable lambda moves its own capture on first call, derefs on second call!
  auto c15_mutable_lam_uam_twice() -> int
  {
    auto p = std::make_unique<int>(42);
    auto f = [p = std::move(p)]() mutable -> int {
      auto q = std::move(p);
      return *q;
    };
    int a = f();
    int b = f();
    return a + b;
  }

  // c16: lambda capturing ref-to-unique_ptr, moving out of it inside lambda
  auto c16_lam_moves_ref_cap() -> int
  {
    auto p = std::make_unique<int>(42);
    auto f = [&p]() -> int {
      auto q = std::move(p);
      return *q;
    };
    int a = f();
    int b = *p;
    return a + b;
  }

  // c17: two calls to lambda that moves ref capture
  auto c17_lam_moves_ref_cap_twice() -> int
  {
    auto p = std::make_unique<int>(42);
    auto f = [&p]() -> int {
      auto q = std::move(p);
      return *q;
    };
    int a = f();
    int b = f();
    return a + b;
  }

  // c18: lambda captures by-value copy of struct containing string_view
  struct AU_LIFETIME(a) SVWrap
  {
    std::string_view AU_IN(a) v;
  };

  auto c18_lam_cap_val_svwrap()
  {
    std::string local = "temporary long string allocated on heap 1234567890";
    SVWrap w{local};
    return [w]() -> char { return w.v[0]; };
  }

  auto c18_call() -> char
  {
    auto f = c18_lam_cap_val_svwrap();
    return f();
  }
} // namespace r1_lambdas
