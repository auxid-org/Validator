// A member that trusted code looks after, with a reason.
#include <auxid/validator.hpp>

AU_PROFILE(strict);

class Owner
{
  public:
  Owner() = default;
  Owner(const Owner &) = delete;
  auto operator=(const Owner &) -> Owner & = delete;

  ~Owner()
  {
    AU_TRUSTED("only this object has it")
    {
      delete m_data;
    }
  }

  private:
  AU_TRUSTED("made and freed by this class") int *m_data = nullptr;
};

class NoReason
{
  public:
  NoReason() = default;
  NoReason(const NoReason &) = delete;
  auto operator=(const NoReason &) -> NoReason & = delete;

  ~NoReason()
  {
  }

  private:
  AU_TRUSTED("") int *m_data = nullptr; // expect: trusted-reason
};

class Untrusted
{
  public:
  Untrusted() = default;
  Untrusted(const Untrusted &) = delete;
  auto operator=(const Untrusted &) -> Untrusted & = delete;

  ~Untrusted()
  {
  }

  private:
  int *m_data = nullptr; // expect: raw-pointer
};

// It cannot own this, so its users have to know that it borrows.
class Borrows
{
  AU_TRUSTED("points into something else") int *m_data = nullptr; // expect: raw-pointer
};

class Either
{
  union AU_TRUSTED("m_is_int says which one is alive") Value {
    int i;
    float f;
  };

  AU_TRUSTED("m_is_int says which one is alive") Value m_value { 0 };
  bool m_is_int = true;
};

// What a parameter says about the whole program can be kept, passed on and returned.
struct Settings
{
  int n = 0;
};

class Reader
{
  public:
  explicit Reader(const Settings &AU_IN(static) settings) : m_settings(settings)
  {
  }

  private:
  const Settings &AU_IN(static) m_settings;
};

auto same(const Settings &AU_IN(static) s) -> const Settings &AU_IN(static)
{
  return s;
}

auto passed_on(const Settings &AU_IN(static) s) -> const Settings &AU_IN(static)
{
  return same(s);
}

auto not_static(const Settings &s) -> int
{
  return same(s).n; // expect: lifetime-mismatch
}

auto local() -> int
{
  const Settings s;
  return same(s).n; // expect: lifetime-mismatch
}
