// Caught regression tests: Containers, views, spans, optionals, unique_ptr, range-for
#include <auxid/validator.hpp>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

AU_PROFILE(strict);

namespace r1_containers
{
  // e01: vector::push_back(v[0]) aliasing self element
  auto e01_vec_push_back_self() -> int
  {
    std::vector<int> v{42};
    for (int i = 0; i < 100; ++i)
      v.push_back(v[0]);
    return v[0];
  }

  // e02: vector::emplace_back(v[0])
  auto e02_vec_emplace_back_self() -> int
  {
    std::vector<int> v{42};
    for (int i = 0; i < 100; ++i)
      v.emplace_back(v[0]);
    return v[0];
  }

  // e03: vector::reserve invalidates ref
  auto e03_vec_reserve_inval() -> int
  {
    std::vector<int> v{42};
    int &r = v[0];
    v.reserve(1000);
    return r;
  }

  // e04: vector::resize invalidates ref
  auto e04_vec_resize_inval() -> int
  {
    std::vector<int> v{42};
    int &r = v[0];
    v.resize(1000);
    return r;
  }

  // e05: vector::clear invalidates ref
  auto e05_vec_clear_inval() -> int
  {
    std::vector<int> v{42};
    int &r = v[0];
    v.clear();
    return r;
  }

  // e06: vector::pop_back invalidates back() ref
  auto e06_vec_pop_back_inval() -> int
  {
    std::vector<int> v{42};
    int &r = v.back();
    v.pop_back();
    return r;
  }

  // e07: vector assignment invalidates ref
  auto e07_vec_assign_inval() -> int
  {
    std::vector<int> v{42};
    int &r = v[0];
    v = {1, 2, 3, 4, 5, 6, 7, 8, 9, 10};
    return r;
  }

  // e08: vector<string_view> holding dangling view
  auto e08_vec_of_sv_dangling() -> char
  {
    std::vector<std::string_view> vs;
    {
      std::string s = "temporary long string allocated on heap 1234567890";
      vs.push_back(s);
    }
    return vs[0][0];
  }

  // e09: vector<unique_ptr<int>> element reset while borrowed
  auto e09_vec_uptr_reset() -> int
  {
    std::vector<std::unique_ptr<int>> v;
    v.push_back(std::make_unique<int>(42));
    int &r = *v[0];
    v[0].reset();
    return r;
  }

  // e10: vector<unique_ptr<int>> clear while pointee borrowed
  auto e10_vec_uptr_clear() -> int
  {
    std::vector<std::unique_ptr<int>> v;
    v.push_back(std::make_unique<int>(42));
    int &r = *v[0];
    v.clear();
    return r;
  }

  // e11: unique_ptr::reset while borrowed
  auto e11_uptr_reset() -> int
  {
    auto p = std::make_unique<int>(42);
    int &r = *p;
    p.reset();
    return r;
  }

  // e12: unique_ptr reassign while borrowed
  auto e12_uptr_reassign() -> int
  {
    auto p = std::make_unique<int>(42);
    int &r = *p;
    p = std::make_unique<int>(99);
    return r;
  }

  // e13: optional::reset while borrowed
  auto e13_opt_reset() -> char
  {
    std::optional<std::string> o = std::string("temporary long string allocated on heap 1234567890");
    std::string &r = *o;
    o.reset();
    return r[0];
  }

  // e14: optional = std::nullopt while borrowed
  auto e14_opt_nullopt() -> char
  {
    std::optional<std::string> o = std::string("temporary long string allocated on heap 1234567890");
    std::string &r = *o;
    o = std::nullopt;
    return r[0];
  }

  // e15: optional reassign while borrowed
  auto e15_opt_reassign() -> char
  {
    std::optional<std::string> o = std::string("temporary long string allocated on heap 1234567890");
    std::string &r = *o;
    o = std::string("another long string allocated on heap 9876543210");
    return r[0];
  }

  // e16: string::operator+= invalidates string_view
  auto e16_str_append_sv() -> char
  {
    std::string s = "short";
    std::string_view v = s;
    s += " appending a very long string to force heap reallocation 1234567890";
    return v[0];
  }

  // e17: string reassign invalidates string_view
  auto e17_str_reassign_sv() -> char
  {
    std::string s = "temporary long string allocated on heap 1234567890";
    std::string_view v = s;
    s = "completely different long string allocated on heap 9876543210";
    return v[0];
  }

  // e18: span::subspan outliving vector
  auto e18_span_subspan_dangling() -> int
  {
    std::span<const int> sp;
    {
      std::vector<int> v{1, 2, 3};
      sp = std::span<const int>(v).subspan(1);
    }
    return sp[0];
  }

  // e19: range-for mutating vector via lambda
  auto e19_range_for_mut_lambda() -> int
  {
    std::vector<int> v{1, 2, 3};
    int sum = 0;
    for (int x : v)
    {
      auto f = [&]() -> void {
        for (int i = 0; i < 100; ++i)
          v.push_back(i);
      };
      f();
      sum += x;
    }
    return sum;
  }

  // e20: unique_ptr<string_view> holding dangling view
  auto e20_uptr_sv_dangling() -> char
  {
    std::unique_ptr<std::string_view> p;
    {
      std::string s = "temporary long string allocated on heap 1234567890";
      p = std::make_unique<std::string_view>(s);
    }
    return (*p)[0];
  }

  // e21: vector::swap invalidation
  auto e21_vec_swap_inval() -> int
  {
    std::vector<int> v1{42};
    int &r = v1[0];
    {
      std::vector<int> v2{99};
      v1.swap(v2);
    }
    return r;
  }

  // e22: std::swap on vectors
  auto e22_std_swap_vec() -> int
  {
    std::vector<int> v1{42};
    int &r = v1[0];
    {
      std::vector<int> v2{99};
      std::swap(v1, v2);
    }
    return r;
  }

  // e23: string_view::substr outliving string
  auto e23_sv_substr_dangling() -> char
  {
    std::string_view sub;
    {
      std::string s = "temporary long string allocated on heap 1234567890";
      std::string_view v = s;
      sub = v.substr(1, 5);
    }
    return sub[0];
  }

  // e24: range-for with custom container begin/end
  class CustomRange
  {
    std::vector<int> m_v{1, 2, 3};

public:
    class Iter
    {
      const std::vector<int> *m_p;
      size_t m_i;

public:
      Iter(const std::vector<int> *p, size_t i) : m_p(p), m_i(i)
      {
      }
      auto operator*() const -> int
      {
        return (*m_p)[m_i];
      }
      auto operator++() -> Iter &
      {
        ++m_i;
        return *this;
      }
      auto operator!=(const Iter &o) const -> bool
      {
        return m_i != o.m_i;
      }
    };
    auto begin() const -> Iter
    {
      return Iter(&m_v, 0);
    }
    auto end() const -> Iter
    {
      return Iter(&m_v, m_v.size());
    }
    auto grow() -> void
    {
      for (int i = 0; i < 100; ++i)
        m_v.push_back(i);
    }
  };

  auto e24_custom_range_mut() -> int
  {
    CustomRange r;
    int sum = 0;
    for (int x : r)
    {
      r.grow();
      sum += x;
    }
    return sum;
  }

  // e25: vector<bool> proxy reference
  auto e25_vec_bool() -> bool
  {
    std::vector<bool> v{true};
    bool b = v[0];
    return b;
  }
} // namespace r1_containers
