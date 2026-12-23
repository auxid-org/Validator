// Caught regression tests: Classes, ctors, dtors, virtuals, inheritance, operators, friends
#include <auxid/validator.hpp>
#include <memory>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

AU_PROFILE(strict);

namespace r1_classes
{
  // f01: destructor order of local variables (r declared before s, so s dies before ~r reads it!)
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

  auto f01_dtor_order_locals() -> void
  {
    DtorReader r;
    std::string s = "temporary long string allocated on heap 1234567890";
    r.set(s);
  }

  // f02: destructor order of class members (r declared before s -> s destroyed first -> ~r UAF!)
  struct MemberDtorOrder
  {
    DtorReader r;
    std::string s = "temporary long string allocated on heap 1234567890";
    MemberDtorOrder()
    {
      r.set(s);
    }
  };

  auto f02_dtor_order_members() -> void
  {
    MemberDtorOrder m;
    (void)m;
  }



  // f04: constructor borrows by-value parameter into member
  class AU_LIFETIME(t) CtorByVal
  {
    std::string_view AU_IN(t) m_v;

public:
    explicit CtorByVal(std::string s) : m_v(s)
    {
    }
    auto first() const -> char
    {
      return m_v[0];
    }
  };

  auto f04_ctor_by_val() -> char
  {
    CtorByVal c("temporary long string allocated on heap 1234567890");
    return c.first();
  }



  // f06: default member initializer reads later-declared uninitialized member
  struct DefInitOrder
  {
    int b = a;
    int a = 42;
  };

  auto f06_def_init_order() -> int
  {
    DefInitOrder d;
    return d.b;
  }




  // f08: upcast derived holding borrow to non-virtual base?
  struct PlainBase
  {
    int x = 0;
  };

  struct AU_LIFETIME(a) PlainDerived : PlainBase
  {
    std::string_view AU_IN(a) v;
  };

  auto f08_upcast_plain_base() -> PlainBase
  {
    std::string local = "temporary long string allocated on heap 1234567890";
    PlainDerived d{{1}, local};
    return d;
  }

  // f09: conversion operator returning view from temporary
  class StrConv
  {
    std::string m_s = "temporary long string allocated on heap 1234567890";

public:
    operator std::string_view() const
    {
      return m_s;
    }
  };

  auto f09_conv_op_temp() -> char
  {
    std::string_view v = StrConv();
    return v[0];
  }

  // f10: operator overload mutating container while borrowed
  class MutOp
  {
    std::vector<int> m_v{42};

public:
    auto operator[](size_t i) -> int &
    {
      return m_v[i];
    }
    auto operator+=(int n) -> MutOp &
    {
      for (int i = 0; i < 100; ++i)
        m_v.push_back(n + i);
      return *this;
    }
  };

  auto f10_op_overload_mut() -> int
  {
    MutOp m;
    int &r = m[0];
    m += 1;
    return r;
  }

  // f11: friend function mutating private borrowed member
  class FriendBox
  {
    std::vector<int> m_v{42};
    friend auto wreck(FriendBox &b) -> void;

public:
    auto first() -> int &
    {
      return m_v[0];
    }
  };

  auto wreck(FriendBox &b) -> void
  {
    for (int i = 0; i < 100; ++i)
      b.m_v.push_back(i);
  }

  auto f11_friend_mut() -> int
  {
    FriendBox b;
    int &r = b.first();
    wreck(b);
    return r;
  }

  // f12: defaulted copy assignment copying short-lived struct into long-lived struct
  struct AU_LIFETIME(a) CopyHolder
  {
    std::string_view AU_IN(a) v = "static";
  };

  auto f12_copy_assign_holder() -> char
  {
    CopyHolder outer;
    {
      std::string local = "temporary long string allocated on heap 1234567890";
      CopyHolder inner{local};
      outer = inner;
    }
    return outer.v[0];
  }



  // f14: delegating constructor borrowing temporary
  class AU_LIFETIME(a) DelCtor
  {
    std::string_view AU_IN(a) m_v;

public:
    explicit DelCtor(std::string_view AU_IN(a) v) : m_v(v)
    {
    }
    DelCtor() : DelCtor(std::string("temporary long string allocated on heap 1234567890"))
    {
    }
    auto first() const -> char
    {
      return m_v[0];
    }
  };

  auto f14_delegating_ctor_temp() -> char
  {
    DelCtor d;
    return d.first();
  }

  // f15: virtual override returning local or wrong lifetime
  struct VirtBase
  {
    virtual ~VirtBase() = default;
    virtual auto get(const std::string &AU_IN(a) x, const std::string &AU_IN(b) y) const -> std::string_view AU_IN(a)
    {
      (void)y;
      return x;
    }
  };

  struct VirtDerived : VirtBase
  {
    auto get(const std::string &AU_IN(a) x, const std::string &AU_IN(b) y) const -> std::string_view AU_IN(a) override
    {
      (void)x;
      return y;
    }
  };

  auto f15_virt_override_lie(const std::string &x) -> std::string_view
  {
    VirtDerived d;
    const VirtBase &b = d;
    std::string local = "temporary long string allocated on heap 1234567890";
    return b.get(x, local);
  }

  // f16: destructor accessing moved-from or modified string via string_view
  auto f16_dtor_after_mut() -> void
  {
    std::string s = "short";
    DtorReader r;
    r.set(s);
    s += " very long string forcing heap reallocation 12345678901234567890";
  }

  // f17: struct holding unique_ptr moved, then field accessed
  struct MoveStruct
  {
    std::unique_ptr<int> p;
  };

  auto f17_move_struct_uam() -> int
  {
    MoveStruct a{std::make_unique<int>(42)};
    MoveStruct b = std::move(a);
    return *a.p + *b.p;
  }

  // f18: member destructor order with AU_LIFETIME trying to store self member
  struct AU_LIFETIME(a) MemberDtorLifetime
  {
    DtorReader AU_IN(a) r;
    std::string s;
    MemberDtorLifetime() : s("temporary long string allocated on heap 1234567890")
    {
      r.set(s);
    }
  };
} // namespace r1_classes
