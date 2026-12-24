module;
#include <memory>
#include <auxid/validator.hpp>
export module shapes;
AU_PROFILE(strict);

export namespace shapes
{
  struct Open
  {
    Open();
    Open(const Open &) = delete;
    std::unique_ptr<int> size;
    AU_INVARIANT(size != nullptr);
  };

  auto first(const int &AU_IN(a) x, const int &AU_IN(b) y) -> const int &AU_IN(a);
}
