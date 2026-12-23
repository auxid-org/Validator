// Caught regression tests: Moves, loops, branches, control flow, evaluation order
#include <auxid/validator.hpp>
#include <memory>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

AU_PROFILE(strict);

namespace r1_moves_cf
{
  auto push_many(std::vector<int> &v) -> int
  {
    for (int i = 0; i < 100; ++i)
      v.push_back(i);
    return 1;
  }

  // d01: basic use after move on unique_ptr
  auto d01_uam_uptr() -> int
  {
    auto p = std::make_unique<int>(1);
    auto q = std::move(p);
    return *p + *q;
  }

  // d02: use after move in loop (2nd iteration)
  auto d02_uam_loop() -> int
  {
    auto p = std::make_unique<int>(1);
    int sum = 0;
    for (int i = 0; i < 2; ++i)
    {
      sum += *p;
      auto q = std::move(p);
      sum += *q;
    }
    return sum;
  }

  // d03: conditional move
  auto d03_uam_cond(bool c) -> int
  {
    auto p = std::make_unique<int>(1);
    if (c)
    {
      auto q = std::move(p);
      (void)q;
    }
    return *p;
  }

  // d04: move string while borrowed by string_view
  auto d04_move_str_while_borrowed() -> char
  {
    std::string s = "temporary long string allocated on heap 1234567890";
    std::string_view v = s;
    {
      auto s2 = std::move(s);
      (void)s2;
    }
    return v[0];
  }

  // d05: move vector while element borrowed
  auto d05_move_vec_while_borrowed() -> int
  {
    std::vector<int> v{10, 20};
    int &r = v[0];
    {
      auto v2 = std::move(v);
      (void)v2;
    }
    return r;
  }

  // d06: move unique_ptr while pointee borrowed
  auto d06_move_uptr_while_borrowed() -> int
  {
    auto p = std::make_unique<int>(42);
    int &r = *p;
    {
      auto q = std::move(p);
      (void)q;
    }
    return r;
  }

  // d07: move member out of local struct then deref member
  struct BoxPtr
  {
    std::unique_ptr<int> p;
    auto val() const -> int
    {
      return *p;
    }
  };

  auto d07_move_member_local() -> int
  {
    BoxPtr b{std::make_unique<int>(42)};
    auto q = std::move(b.p);
    return *b.p + *q;
  }

  // d08: move member out of local struct then call method on whole struct
  auto d08_move_member_call_method() -> int
  {
    BoxPtr b{std::make_unique<int>(42)};
    auto q = std::move(b.p);
    return b.val() + *q;
  }

  // d09: move out of lvalue reference parameter
  auto d09_steal(std::unique_ptr<int> &p) -> int
  {
    auto q = std::move(p);
    return *q;
  }

  auto d09_call() -> int
  {
    auto p = std::make_unique<int>(42);
    int a = d09_steal(p);
    return a + *p;
  }

  // d10: move out of rvalue ref param, caller still uses it
  auto d10_sink(std::unique_ptr<int> &&p) -> int
  {
    auto q = std::move(p);
    return *q;
  }

  auto d10_call() -> int
  {
    auto p = std::make_unique<int>(42);
    int a = d10_sink(std::move(p));
    return a + *p;
  }

  // d11: comma operator invalidation
  auto d11_comma_inval() -> int
  {
    std::vector<int> v{1};
    int &r = v[0];
    return (push_many(v), r);
  }

  // d12: short-circuit || invalidation
  auto d12_short_circuit_inval() -> bool
  {
    std::vector<int> v{1};
    int &r = v[0];
    return (push_many(v) == 0) || (r == 1);
  }

  // d13: ternary invalidation
  auto d13_ternary_inval() -> int
  {
    std::vector<int> v{1};
    int &r = v[0];
    return (push_many(v) > 0) ? r : 0;
  }

  // d14: goto backward loop causing use-after-move
  auto d14_goto_uam() -> int
  {
    auto p = std::make_unique<int>(42);
    int i = 0;
    int sum = 0;
  again:
    sum += *p;
    auto q = std::move(p);
    sum += *q;
    if (++i < 2)
      goto again;
    return sum;
  }

  // d15: goto backward loop causing borrow invalidation
  auto d15_goto_borrow() -> int
  {
    std::vector<int> v{1};
    int &r = v[0];
    int i = 0;
    int sum = 0;
  again:
    sum += r;
    push_many(v);
    if (++i < 2)
      goto again;
    return sum;
  }

  // d16: switch fallthrough use-after-move
  auto d16_switch_fallthrough(int k) -> int
  {
    auto p = std::make_unique<int>(42);
    switch (k)
    {
    case 0:
    {
      auto q = std::move(p);
      (void)q;
    }
      [[fallthrough]];
    case 1:
      return *p;
    default:
      return 0;
    }
  }

  // d17: continue skips re-initialization after move
  auto d17_continue_skips_reinit() -> int
  {
    auto p = std::make_unique<int>(42);
    int sum = 0;
    for (int i = 0; i < 2; ++i)
    {
      sum += *p;
      auto q = std::move(p);
      sum += *q;
      if (i == 0)
        continue;
      p = std::make_unique<int>(99);
    }
    return sum;
  }


  // d19: evaluation order: argument ref invalidated by sibling argument
  auto d19_take_two(const int &a, int b) -> int
  {
    return a + b;
  }

  auto d19_arg_eval_order() -> int
  {
    std::vector<int> v{1};
    return d19_take_two(v[0], push_many(v));
  }

  // d20: do-while use after move in condition
  auto d20_do_while_uam() -> int
  {
    auto p = std::make_unique<int>(42);
    int x = 0;
    do
    {
      auto q = std::move(p);
      x += *q;
    } while (*p > 0);
    return x;
  }

  // d21: std::exchange moving out of variable
  auto d21_exchange_uam() -> int
  {
    auto p = std::make_unique<int>(42);
    auto q = std::exchange(p, nullptr);
    return *p + *q;
  }

  auto push_many_str(std::vector<std::string> &v) -> std::string
  {
    for (int i = 0; i < 100; ++i)
      v.push_back("filling vector to force reallocation 1234567890");
    return "new value";
  }

  // d22: overloaded operator+= with LHS and RHS modifying same vector
  auto d22_vec_str_plus_eq_unseq() -> char
  {
    std::vector<std::string> v;
    v.push_back("initial long string allocated on heap 1234567890");
    v[0] += push_many_str(v);
    return v[0][0];
  }

  // d23: method call on v[0] with arg mutating v
  auto d23_method_call_lhs_unseq() -> char
  {
    std::vector<std::string> v;
    v.push_back("initial long string allocated on heap 1234567890");
    v[0].append(push_many_str(v));
    return v[0][0];
  }
} // namespace r1_moves_cf
