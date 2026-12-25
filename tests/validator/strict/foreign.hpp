#pragma once
#pragma GCC system_header
// Stands for another library, as GLM is one: so not checked.
namespace nums
{
  template <typename T> struct Vec3
  {
    T x, y, z;
    constexpr Vec3() = default;
    constexpr Vec3(T a, T b, T c) : x(a), y(b), z(c) {}
    constexpr explicit Vec3(T a) : x(a), y(a), z(a) {}
    template <typename U> constexpr auto operator=(const Vec3<U> &o) -> Vec3 & { x = static_cast<T>(o.x); return *this; }
    auto operator[](int i) -> T & { return (&x)[i]; }
  };
  struct Mat { Vec3<float> columns[3]; };
  struct Pointer { float *data; };
  struct Hidden { Pointer inside; int n; };
  struct Either { union { float x; int r; }; };
  struct Unset { float x; Unset() {} };
  struct Initial { float x = 1.0f; };
  struct Copied { float x; Copied() = default; Copied(const Copied &o) : x(o.x) {} };
  struct Destroyed { float x; ~Destroyed() {} };
  struct Virtual { float x; virtual auto f() -> void {} };
  struct Mutable { mutable float x; };
  struct Address { float x; auto operator&() -> float * { return nullptr; } };
  struct Volatile { volatile int x; };
  struct Function { void (*f)(); };
  struct Reference { int &x; };
  struct Member { int Vec3<int>::*which; };
}
