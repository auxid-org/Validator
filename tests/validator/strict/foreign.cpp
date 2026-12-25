// Classes of another library that are nothing but numbers. Strict can hold them, but not call their functions.
#include <auxid/validator.hpp>

#include "foreign.hpp"

#include <span>
#include <vector>

AU_PROFILE(strict);

constexpr nums::Vec3<float> ONE{1.0f, 1.0f, 1.0f};
struct Node
{
  nums::Vec3<float> at{};
  nums::Mat turn{};
};

auto sum(const nums::Vec3<float> &v) -> float { return v.x + v.y + v.z; }

auto moved(Node n) -> Node
{
  n.at.x = 2.0f;
  n.turn.columns[1] = n.at;
  return n;
}

auto total(std::span<const nums::Vec3<float>> all) -> float
{
  float t = 0.0f;
  for (const nums::Vec3<float> &v : all)
    t += sum(v);
  return t;
}

auto use() -> float
{
  std::vector<nums::Vec3<float>> all;
  nums::Vec3<float> v{};
  v.y = 3.0f;
  all.push_back(v);
  all.push_back(ONE);
  const Node n = moved(Node{});
  return total(all) + n.at.x;
}

auto bad_Address(const nums::Address &v) -> int { static_cast<void>(v); return 1; } // expect: unknown-library
auto bad_Copied(const nums::Copied &v) -> int { static_cast<void>(v); return 1; } // expect: unknown-library
auto bad_Destroyed(const nums::Destroyed &v) -> int { static_cast<void>(v); return 1; } // expect: unknown-library
auto bad_Either(const nums::Either &v) -> int { static_cast<void>(v); return 1; } // expect: unknown-library
auto bad_Function(const nums::Function &v) -> int { static_cast<void>(v); return 1; } // expect: unknown-library
auto bad_Hidden(const nums::Hidden &v) -> int { static_cast<void>(v); return 1; } // expect: unknown-library
auto bad_Initial(const nums::Initial &v) -> int { static_cast<void>(v); return 1; } // expect: unknown-library
auto bad_Member(const nums::Member &v) -> int { static_cast<void>(v); return 1; } // expect: unknown-library
auto bad_Mutable(const nums::Mutable &v) -> int { static_cast<void>(v); return 1; } // expect: unknown-library
auto bad_Pointer(const nums::Pointer &v) -> int { static_cast<void>(v); return 1; } // expect: unknown-library
auto bad_Reference(const nums::Reference &v) -> int { static_cast<void>(v); return 1; } // expect: unknown-library
auto bad_Unset(const nums::Unset &v) -> int { static_cast<void>(v); return 1; } // expect: unknown-library
auto bad_Virtual(const nums::Virtual &v) -> int { static_cast<void>(v); return 1; } // expect: unknown-library
auto bad_Volatile(const nums::Volatile &v) -> int { static_cast<void>(v); return 1; } // expect: unknown-library
auto bad_assign(nums::Vec3<float> &v, const nums::Vec3<int> &w) -> void { v = w; } // expect: unchecked-call
auto bad_ctor(float a) -> float { const nums::Vec3<float> v(a, a, a); return v.x; } // expect: unchecked-call
auto bad_dangle() -> const float & { const nums::Vec3<float> v{}; return v.x; } // expect: dangling-borrow
auto bad_index(nums::Vec3<float> v, int i) -> float { return v[i]; } // expect: unchecked-call
auto bad_invalid() -> float { std::vector<nums::Vec3<float>> all; all.push_back(nums::Vec3<float>{}); const float &x = all[0].x; all.clear(); return x; } // expect: invalidated-borrow
auto bad_uninit() -> float { nums::Vec3<float> v; return v.x; } // expect: uninitialized
struct Holder { nums::Vec3<float> v; };
auto bad_uninit_member() -> float { Holder a; return a.v.x; } // expect: uninitialized
auto needs(AU_NEEDS_SEND AU_NEEDS_SYNC nums::Mat m) -> float
{
  return m.columns[0].x;
}

auto gives() -> float
{
  return needs(nums::Mat{});
}
