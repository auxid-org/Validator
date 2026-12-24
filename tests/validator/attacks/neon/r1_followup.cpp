// Round 1 follow-up probes (still BEFORE reading src/borrow.cpp)
#include <auxid/validator.hpp>
#include <initializer_list>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

AU_PROFILE(strict);

namespace r1_followup
{
  auto push_many_str(std::vector<std::string> &v) -> std::string
  {
    for (int i = 0; i < 100; ++i)
      v.push_back("filling vector to force reallocation 1234567890");
    return "new value 123456789012345678901234567890";
  }

  // h1: member operator= evaluates LHS v[0] BEFORE RHS push_many_str(v)! (C++17+)
  auto h1_vec_str_assign_uaf() -> char
  {
    std::vector<std::string> v;
    v.push_back("initial long string allocated on heap 1234567890");
    v[0] = push_many_str(v);
    return v[0][0];
  }

  // h2: member operator+= evaluates LHS v[0] BEFORE RHS push_many_str(v)!
  auto h2_vec_str_plus_eq_uaf() -> char
  {
    std::vector<std::string> v;
    v.push_back("initial long string allocated on heap 1234567890");
    v[0] += push_many_str(v);
    return v[0][0];
  }

  // h3: C++20 parenthesized aggregate init does NOT extend temporary lifetime!
  auto make_str() -> std::string
  {
    return "temporary long string allocated on heap 1234567890";
  }

  struct AU_LIFETIME(a) RefAgg
  {
    const std::string &AU_IN(a) r;
  };

  auto h3_paren_agg_temp_ref() -> char
  {
    RefAgg a(make_str());
    return a.r[0];
  }

  // h4: non-virtual destructor deleted through base unique_ptr
  struct NonVirtBase
  {
    int x = 1;
    ~NonVirtBase() = default;
  };

  struct NonVirtDerived : NonVirtBase
  {
    std::string s;
    NonVirtDerived() : s("long string allocated on heap 1234567890")
    {
    }
  };

  auto h4_non_virt_dtor_uptr() -> void
  {
    std::unique_ptr<NonVirtBase> p = std::make_unique<NonVirtDerived>();
    (void)p;
  }

  // h5: dangling std::initializer_list passed to std::vector ctor
  auto h5_get_il() -> std::initializer_list<int>
  {
    return {1, 2, 3, 4, 5};
  }

  auto h5_use_il() -> int
  {
    std::vector<int> v(h5_get_il());
    return v[0];
  }

  // h6: member destructor order with AU_LIFETIME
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

  struct AU_LIFETIME(a) MemberDtorOrder
  {
    DtorReader AU_IN(a) r;
    std::string s;
    MemberDtorOrder() : s("temporary long string allocated on heap 1234567890")
    {
      r.set(s);
    }
  };

  auto h6_member_dtor_order() -> void
  {
    MemberDtorOrder m;
    (void)m;
  }

  // h7: uninitialized member via ctor init order
  struct CtorInitOrder
  {
    int b;
    int a;
    CtorInitOrder() : a(42), b(a)
    {
    }
  };

  auto h7_ctor_init_order() -> int
  {
    CtorInitOrder c;
    return c.b;
  }

  // h8: uninitialized member omitted in ctor
  struct UninitMember
  {
    int a;
    int b;
    UninitMember() : a(1)
    {
    }
  };

  auto h8_uninit_member() -> int
  {
    UninitMember u;
    return u.b;
  }

  // h9: uninitialized aggregate local
  struct PlainAgg
  {
    int a;
    int b;
  };

  auto h9_uninit_agg() -> int
  {
    PlainAgg p;
    return p.a;
  }

  // h10: vector<string> push_back inside member call on v[0]: v[0].append(push_many_str(v))
  auto h10_method_call_lhs_uaf() -> char
  {
    std::vector<std::string> v;
    v.push_back("initial long string allocated on heap 1234567890");
    v[0].append(push_many_str(v));
    return v[0][0];
  }
} // namespace r1_followup
