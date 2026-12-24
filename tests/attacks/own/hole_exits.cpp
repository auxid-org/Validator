#include <auxid/validator.hpp>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>
AU_PROFILE(strict);
constinit const std::string first{"first"};
constexpr std::string_view plain = "plain";
struct Early { ~Early() { if (first.size() == plain.size()) return; } }; // Right: first is destroyed after all of these.
constinit const Early early{};
extern const std::string late;
struct AU_LIFETIME(a) Ref { const std::string &AU_IN(a) r; };
constinit const Ref AU_IN(static) view{late};
auto length() -> std::size_t { return late.size(); }
struct Direct { ~Direct() { if (late.empty()) return; } };
struct Calls { ~Calls() { if (length() == 1) return; } };
struct Views { ~Views() { if (view.r.empty()) return; } };
struct Member { Direct d; };
struct Holds { std::optional<Direct> o; std::vector<Calls> v; };
struct Base { virtual ~Base() = default; };
struct Derived : Base { ~Derived() override { if (late.empty()) return; } };
struct Owner { std::unique_ptr<Base> p; };
struct Trusts { ~Trusts() { AU_TRUSTED("late has no destructor that matters") { if (late.empty()) return; } } };
struct Never { ~Never() { if (late.empty()) return; } }; // Right: no global has one.
struct Self { std::string s; ~Self(); };
constinit const Self self{};
Self::~Self() { if (self.s.empty()) return; }
struct Pointer { auto (*f)() -> std::size_t = length; ~Pointer() { if (f && f() == 1) return; } };
constinit const Calls calls{};
constinit const Views views{};
constinit const Holds holds{};
constinit const Owner owner{};
constinit const Trusts trusts{};
constinit const Pointer pointer{};
constinit const std::string late{"late"};
auto use() -> std::size_t
{
  static const Member local{};
  const Never n;
  return length();
}
auto main() -> int { return static_cast<int>(use()); }
