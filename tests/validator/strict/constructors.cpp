// A constructor that nobody wrote calls those of the bases and members, which may need trusted code.
#include <auxid/validator.hpp>
#include <memory>
#include <vector>

AU_PROFILE(strict);

class Base
{
  protected:
  AU_NEEDS_TRUSTED("the class keeps some promise") Base()
  {
  }
};

struct Implied : Base
{
  int n = 1;
};

struct Written : Base
{
  int n;

  Written() : n(1) // expect: needs-trusted
  {
  }
};

struct Vouched : Base
{
  AU_TRUSTED("it does") Vouched()
  {
  }
};

template<typename T> struct Generic : Base
{
  T value;

  AU_TRUSTED("it does") explicit Generic(T v) : value(v)
  {
  }
};

class Member
{
  public:
  AU_NEEDS_TRUSTED("somebody looks after it") Member()
  {
  }
};

struct Holds
{
  Member m;
};

struct HoldsTrusted
{
  AU_TRUSTED("this class does") Member m;
};

// Trusted code in a template counts wherever the template is written.
struct Numbered
{
  AU_NEEDS_TRUSTED("the number is not taken") explicit Numbered(int number) : n(number)
  {
  }

  int n;
};

template<typename T> struct Outside
{
  auto make() -> int;
};

template<typename T> auto Outside<T>::make() -> int
{
  AU_TRUSTED("knows what Numbered needs")
  {
    const Numbered inside(1);
  }
  return 1;
}

auto outside() -> int
{
  Outside<int> o;
  return o.make();
}

auto use() -> int
{
  const Implied a; // expect: needs-trusted
  const Holds b;   // expect: needs-trusted
  const Vouched c;
  const HoldsTrusted d;
  const Generic<int> e(2);
  const auto f = std::make_unique<Implied>(); // expect: needs-trusted
  const std::vector<Implied> g(3);            // expect: needs-trusted
  return e.value;
}
