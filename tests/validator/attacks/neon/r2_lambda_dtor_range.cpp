// Round 2: Lambda template store_through, C-array drop_uses, own range-for, ctor uninit
#include <auxid/validator.hpp>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

AU_PROFILE(strict);

namespace r2_lambda_dtor_range
{
  // x01: const-ref lambda param stores callee's local into caller's captured reference!
  template<typename F> auto x01_invoke(const F &f) -> void
  {
    std::string local = "temporary long string allocated on heap 1234567890";
    f(local);
  }

  auto x01_lambda_invoke_const_ref_uaf() -> char
  {
    std::string_view out = "static";
    auto setter = [&out](const std::string &s) -> void { out = s; };
    x01_invoke(setter);
    return out[0];
  }

  // x02: by-value lambda param stores callee's local into caller's captured reference!
  template<typename F> auto x02_invoke_val(F f) -> void
  {
    std::string local = "temporary long string allocated on heap 1234567890";
    f(local);
  }

  auto x02_lambda_invoke_by_val_uaf() -> char
  {
    std::string_view out = "static";
    auto setter = [&out](const std::string &s) -> void { out = s; };
    x02_invoke_val(std::move(setter));
    return out[0];
  }

  // x03: C array of borrow-holding class with non-trivial destructor (drop_uses returns false!)
  class AU_LIFETIME(a) DtorReader
  {
    std::string_view AU_IN(a) m_v = "static";
    char m_sink = 0;

public:
    auto set(std::string_view AU_IN(a) v) -> void
    {
      m_v = v;
    }
    ~DtorReader()
    {
      if (!m_v.empty())
        m_sink = m_v[0];
    }
  };

  auto x03_dtor_array_uaf() -> void
  {
    DtorReader arr[1];
    std::string s = "temporary long string allocated on heap 1234567890";
    arr[0].set(s);
  }

  // x04: C array of optional<DtorReader> overwritten after s dies
  auto x04_dtor_array_opt_uaf() -> void
  {
    std::optional<DtorReader> arr[1];
    {
      std::string s = "temporary long string allocated on heap 1234567890";
      DtorReader r;
      r.set(s);
      arr[0] = r;
    }
    arr[0] = std::nullopt;
  }

  // x05: own range-for where begin() returns nullptr and end() returns &x -> null deref!
  struct NullRange
  {
    int x = 42;
    auto begin() const -> const int *
    {
      return nullptr;
    }
    auto end() const -> const int *
    {
      return &x;
    }
  };

  auto x05_own_range_null_begin() -> int
  {
    NullRange r;
    int sum = 0;
    for (int v : r)
      sum += v;
    return sum;
  }

  // x06: own range-for where begin() returns &x and end() returns nullptr -> stack OOB!
  struct BadEndRange
  {
    int x = 42;
    auto begin() const -> const int *
    {
      return &x;
    }
    auto end() const -> const int *
    {
      return nullptr;
    }
  };

  auto x06_own_range_bad_end() -> int
  {
    BadEndRange r;
    int sum = 0;
    for (int v : r)
      sum += v;
    return sum;
  }

  // x07: own range-for where end() mutates container and invalidates begin() pointer!
  struct MutEndRange
  {
    std::vector<int> v;
    MutEndRange()
    {
      v.push_back(42);
    }
    auto begin() const -> const int *
    {
      return v.data();
    }
    auto end() -> const int *
    {
      for (int i = 0; i < 100; ++i)
        v.push_back(i);
      return v.data();
    }
  };

  auto x07_own_range_mutating_end() -> int
  {
    MutEndRange r;
    int sum = 0;
    for (int x : r)
      sum += x;
    return sum;
  }

  // x08: ternary with RefAgg temporary
  auto make_str() -> std::string
  {
    return "temporary long string allocated on heap 1234567890";
  }

  struct AU_LIFETIME(a) RefAgg
  {
    const std::string &AU_IN(a) r;
  };

  auto x08_agg_ternary_temp_ref(bool cond, const std::string &s) -> char
  {
    RefAgg a = cond ? RefAgg{make_str()} : RefAgg{s};
    return a.r[0];
  }

  // x09: ctor body reading uninitialized member
  struct ReadUninitBody
  {
    int a;
    ReadUninitBody()
    {
      int y = a;
      a = y + 1;
    }
  };

  auto x09_ctor_read_uninit_in_body() -> int
  {
    ReadUninitBody r;
    return r.a;
  }

  // x10: uninitialized raw pointer member passed to unique_ptr<const int>
  struct UninitPtr
  {
    const int *AU_IN(static) p;
    UninitPtr()
    {
    }
  };

  auto x10_uninit_raw_ptr_member() -> const int *AU_IN(static)
  {
    UninitPtr u;
    return u.p;
  }
} // namespace r2_lambda_dtor_range
