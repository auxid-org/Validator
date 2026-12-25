// What several declarations of the same thing say has to fit together, and trusted code always says why.
#include <auxid/validator.hpp>

#include <memory>
#include <string_view>

AU_PROFILE(strict);

struct Counted
{
  std::shared_ptr<int> p;
};

// The mark is only on the definition, but whoever sees the first declaration has to know.
auto watch(const Counted &x) -> void;
AU_TRUSTED("only pretends to use threads") auto watch(AU_NEEDS_SYNC const Counted &x) -> void
{
  static_cast<void>(x);
}
auto use(const Counted &c) -> void
{
  watch(c); // expect: not-sync
}

// No definition in this file.
auto pick(std::string_view AU_IN(a) x, std::string_view AU_IN(b) y) -> std::string_view AU_IN(a);
auto pick(std::string_view AU_IN(a) x, std::string_view AU_IN(b) y) -> std::string_view AU_IN(b); // expect: annotation-mismatch
auto same(std::string_view AU_IN(a) x, std::string_view AU_IN(b) y) -> std::string_view AU_IN(a);
auto same(std::string_view AU_IN(a) x, std::string_view AU_IN(b) y) -> std::string_view AU_IN(a);

auto number() -> int;
AU_TRUSTED("") const int g_first = number(); // expect: trusted-reason
AU_TRUSTED("number() does nothing else") const int g_second = number();

struct AU_TRUSTED("") Empty // expect: trusted-reason
{
  int *p = nullptr;
};
struct AU_TRUSTED("nobody follows it") Said
{
  int *p = nullptr;
};
